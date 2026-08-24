from __future__ import annotations

import argparse
import json
import threading
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from .config import resolve_workspace
from .voice_control_client import VoiceControlHttpClient, execute_command, render_status_bar
from .voice_control_service import VoiceControlBackend, create_server


@dataclass
class ControlClientStep:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class ControlClientAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    mode: str
    base_url: str
    steps: list[ControlClientStep]
    artifacts: dict[str, str] = field(default_factory=dict)


def _step_ok(name: str, **details: Any) -> ControlClientStep:
    return ControlClientStep(name=name, status="ok", details=details)


def _step_fail(name: str, error: str, **details: Any) -> ControlClientStep:
    return ControlClientStep(name=name, status="fail", details=details, error=error)


def _run_step(name: str, fn: Callable[[], dict[str, Any] | None]) -> ControlClientStep:
    try:
        return _step_ok(name, **(fn() or {}))
    except Exception as exc:
        return _step_fail(name, f"{type(exc).__name__}: {exc}")


def build_report(workspace: Path, repo_root: Path) -> ControlClientAcceptanceReport:
    workspace = workspace.resolve()
    repo_root = repo_root.resolve()
    backend = VoiceControlBackend(workspace, repo_root, dry_run=True)
    server = create_server(backend, "127.0.0.1", 0)
    host, port = server.server_address
    base_url = f"http://{host}:{port}"
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    steps: list[ControlClientStep] = []
    client = VoiceControlHttpClient(base_url)
    context: dict[str, Any] = {}
    try:
        steps.append(_run_step("client_health_status_and_scenes", lambda: _check_health_status_scenes(client, context)))
        steps.append(_run_step("client_scene_button_sequence", lambda: _check_scene_buttons(client, context)))
        steps.append(_run_step("client_dialogue_toggle_switch", lambda: _check_dialogue_toggle(client)))
        steps.append(_run_step("client_status_bar_rendering", lambda: _check_status_bar(client)))
        steps.append(_run_step("client_stop_all_cleanup", lambda: _check_stop_all(client)))
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)
    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return ControlClientAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        mode="embedded_http_dry_run_client",
        base_url=base_url,
        steps=steps,
        artifacts={"control_log": str(backend.logger.path)},
    )


def _args(**overrides: Any) -> argparse.Namespace:
    defaults = {
        "command": "status",
        "scene_id": "",
        "force": False,
        "audio_source": "alsa",
        "max_turns": 0,
        "max_seconds": 0.0,
        "actions_config": "",
        "log_limit": 20,
    }
    defaults.update(overrides)
    return argparse.Namespace(**defaults)


def _check_health_status_scenes(client: VoiceControlHttpClient, context: dict[str, Any]) -> dict[str, Any]:
    health = execute_command(client, _args(command="health"))
    status = execute_command(client, _args(command="status"))
    scenes = execute_command(client, _args(command="scenes"))
    for name, result in [("health", health), ("status", status), ("scenes", scenes)]:
        if not result.ok:
            raise AssertionError(f"{name} command failed: status={result.status} body={result.body}")
    scene_rows = scenes.body.get("scenes", [])
    if not isinstance(scene_rows, list) or not scene_rows:
        raise AssertionError(f"scenes command returned no scene buttons: {scenes.body}")
    context["scene_ids"] = [str(scene["id"]) for scene in scene_rows if isinstance(scene, dict) and scene.get("id")]
    if not context["scene_ids"]:
        raise AssertionError(f"no usable scene IDs returned: {scenes.body}")
    return {
        "dry_run": health.body.get("dry_run"),
        "initial_state": status.body.get("state"),
        "scene_count": len(context["scene_ids"]),
    }


def _check_scene_buttons(client: VoiceControlHttpClient, context: dict[str, Any]) -> dict[str, Any]:
    played: list[str] = []
    for scene_id in context.get("scene_ids", []):
        result = execute_command(client, _args(command="play", scene_id=scene_id))
        if not result.ok or result.body.get("state") != "guide_playing":
            raise AssertionError(f"play command failed for {scene_id}: status={result.status} body={result.body}")
        played.append(scene_id)
        status = execute_command(client, _args(command="status"))
        if not status.ok or status.body.get("active_scene_id") != scene_id:
            raise AssertionError(f"status did not show active scene {scene_id}: {status.body}")
    stop = execute_command(client, _args(command="stop-guide"))
    if not stop.ok or stop.body.get("state") != "idle":
        raise AssertionError(f"stop-guide command failed: status={stop.status} body={stop.body}")
    return {"played_scene_ids": played, "final_state": stop.body.get("state")}


def _check_dialogue_toggle(client: VoiceControlHttpClient) -> dict[str, Any]:
    start = execute_command(client, _args(command="toggle-dialogue", max_turns=2, max_seconds=60))
    if not start.ok or start.body.get("action") != "started" or start.body.get("state") != "dialogue_active":
        raise AssertionError(f"toggle-dialogue start failed: status={start.status} body={start.body}")
    status = execute_command(client, _args(command="status"))
    if not status.ok or not status.body.get("dialogue_running"):
        raise AssertionError(f"status did not show dialogue running: {status.body}")
    stop = execute_command(client, _args(command="toggle-dialogue"))
    if not stop.ok or stop.body.get("action") != "stopped" or stop.body.get("state") != "idle":
        raise AssertionError(f"toggle-dialogue stop failed: status={stop.status} body={stop.body}")
    return {"start_action": start.body.get("action"), "stop_action": stop.body.get("action")}


def _check_status_bar(client: VoiceControlHttpClient) -> dict[str, Any]:
    status = execute_command(client, _args(command="status"))
    if not status.ok:
        raise AssertionError(f"status command failed: status={status.status} body={status.body}")
    rendered = render_status_bar(status.body)
    if "状态:" not in rendered or "对话:" not in rendered or "导览:" not in rendered:
        raise AssertionError(f"status bar rendering missing expected fields: {rendered}")
    return {"rendered": rendered}


def _check_stop_all(client: VoiceControlHttpClient) -> dict[str, Any]:
    result = execute_command(client, _args(command="stop-all"))
    if not result.ok or result.body.get("state") != "idle" or result.body.get("busy"):
        raise AssertionError(f"stop-all command failed: status={result.status} body={result.body}")
    return {"state": result.body.get("state"), "busy": result.body.get("busy")}


def render_markdown(report: ControlClientAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Control Client Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- Mode: `{report.mode}`",
        f"- Base URL: `{report.base_url}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Error |",
        "| --- | --- | --- |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | `{step.error or ''}` |")
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for name, path in report.artifacts.items():
            lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    return workspace / "reports" / "control_client_acceptance" / stamp


def write_report(report: ControlClientAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run an embedded HTTP dry-run acceptance check for the Android-like CLI simulator.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    report = build_report(workspace, repo_root)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Control client acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
