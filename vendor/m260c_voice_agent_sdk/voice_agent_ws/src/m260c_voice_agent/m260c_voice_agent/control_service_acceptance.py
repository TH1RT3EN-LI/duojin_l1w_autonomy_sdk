from __future__ import annotations

import argparse
import json
import threading
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from .config import resolve_workspace
from .voice_control_client import HttpResult, VoiceControlHttpClient
from .voice_control_service import VoiceControlBackend, create_server, with_request_id


@dataclass
class ControlServiceStep:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class ControlServiceAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    mode: str
    steps: list[ControlServiceStep]
    base_url: str | None = None
    artifacts: dict[str, str] = field(default_factory=dict)


def _step_ok(name: str, **details: Any) -> ControlServiceStep:
    return ControlServiceStep(name=name, status="ok", details=details)


def _step_fail(name: str, error: str, **details: Any) -> ControlServiceStep:
    return ControlServiceStep(name=name, status="fail", details=details, error=error)


def _run_step(name: str, fn: Callable[[], dict[str, Any] | None]) -> ControlServiceStep:
    try:
        details = fn() or {}
        return _step_ok(name, **details)
    except Exception as exc:
        return _step_fail(name, f"{type(exc).__name__}: {exc}")


def build_backend_report(workspace: Path, repo_root: Path) -> ControlServiceAcceptanceReport:
    workspace = workspace.resolve()
    repo_root = repo_root.resolve()
    backend = VoiceControlBackend(workspace, repo_root, dry_run=True)
    steps: list[ControlServiceStep] = []
    context: dict[str, Any] = {}

    def check_health() -> dict[str, Any]:
        health = backend.health()
        if not health.get("ok") or health.get("service") != "m260c_voice_control_service":
            raise AssertionError(f"unexpected health response: {health}")
        status = backend.status()
        if status.get("state") != "idle" or status.get("busy"):
            raise AssertionError(f"unexpected initial status: {status}")
        return {"state": status.get("state"), "dry_run": health.get("dry_run")}

    steps.append(_run_step("health_and_initial_status", check_health))

    def check_scenes() -> dict[str, Any]:
        scenes_body = backend.list_scenes()
        scenes = scenes_body.get("scenes")
        if not isinstance(scenes, list) or not scenes:
            raise AssertionError(f"guide scenes must be a non-empty list: {scenes_body}")
        for scene in scenes:
            for key in ["id", "title", "text", "audio_ready"]:
                if key not in scene:
                    raise AssertionError(f"scene is missing {key}: {scene}")
            if not isinstance(scene["audio_ready"], bool):
                raise AssertionError(f"audio_ready must be boolean: {scene}")
        audio_file_count = sum(1 for scene in scenes if scene.get("audio_file"))
        audio_ready_count = sum(1 for scene in scenes if scene.get("audio_file") and scene.get("audio_ready"))
        if audio_file_count and audio_ready_count != audio_file_count:
            raise AssertionError(f"not all configured guide audio files are ready: {audio_ready_count}/{audio_file_count}")
        context["scene_id"] = scenes[0]["id"]
        return {"scene_count": len(scenes), "audio_ready_count": audio_ready_count, "first_scene_id": context["scene_id"]}

    steps.append(_run_step("guide_scene_contract", check_scenes))

    def check_guide_to_dialogue_flow() -> dict[str, Any]:
        scene_id = str(context["scene_id"])
        status, body = backend.play_guide(scene_id, request_id="acceptance-play")
        if status != 200 or body.get("state") != "guide_playing":
            raise AssertionError(f"guide play failed: status={status} body={body}")
        current = backend.status()
        if not current.get("guide_playing") or current.get("dialogue_running"):
            raise AssertionError(f"guide status mismatch: {current}")
        conflict_status, conflict_body = backend.start_dialogue({"max_turns": 2})
        if conflict_status != 409 or conflict_body.get("error_code") != "guide_playing":
            raise AssertionError(f"dialogue conflict missing: status={conflict_status} body={conflict_body}")
        forced_status, forced_body = backend.start_dialogue({"force": True, "max_turns": 2, "max_seconds": 60})
        if forced_status != 200 or forced_body.get("state") != "dialogue_active":
            raise AssertionError(f"force dialogue start failed: status={forced_status} body={forced_body}")
        if "--max-turns" not in forced_body.get("command", []) or "--max-seconds" not in forced_body.get("command", []):
            raise AssertionError(f"bounded dialogue options not present: {forced_body}")
        guide_conflict_status, guide_conflict_body = backend.play_guide(scene_id)
        if guide_conflict_status != 409 or guide_conflict_body.get("error_code") != "dialogue_running":
            raise AssertionError(f"guide conflict missing: status={guide_conflict_status} body={guide_conflict_body}")
        return {"scene_id": scene_id, "final_state": backend.status().get("state")}

    steps.append(_run_step("guide_dialogue_mutex_and_force", check_guide_to_dialogue_flow))

    def check_toggle_and_stop_all() -> dict[str, Any]:
        status, body = backend.toggle_dialogue()
        if status != 200 or body.get("action") != "stopped" or body.get("state") != "idle":
            raise AssertionError(f"toggle stop failed: status={status} body={body}")
        status, body = backend.toggle_dialogue({"max_turns": 1})
        if status != 200 or body.get("action") != "started" or body.get("state") != "dialogue_active":
            raise AssertionError(f"toggle start failed: status={status} body={body}")
        status, body = backend.stop_all()
        if status != 200 or body.get("state") != "idle" or backend.status().get("busy"):
            raise AssertionError(f"stop all failed: status={status} body={body}")
        return {"state": backend.status().get("state")}

    steps.append(_run_step("toggle_and_stop_all", check_toggle_and_stop_all))

    def check_error_contract() -> dict[str, Any]:
        missing_status, missing_body = backend.play_guide("")
        unknown_status, unknown_body = backend.play_guide("unknown-scene")
        invalid_status, invalid_body = backend.start_dialogue({"audio_source": "bad"})
        wrapped = with_request_id({"ok": True}, request_id="android-request-1")
        if missing_status != 400 or missing_body.get("error_code") != "missing_scene_id":
            raise AssertionError(f"missing scene error mismatch: {missing_status} {missing_body}")
        if unknown_status != 404 or unknown_body.get("error_code") != "scene_not_found":
            raise AssertionError(f"unknown scene error mismatch: {unknown_status} {unknown_body}")
        if invalid_status != 400 or invalid_body.get("error_code") != "invalid_dialogue_options":
            raise AssertionError(f"invalid dialogue error mismatch: {invalid_status} {invalid_body}")
        if wrapped.get("request_id") != "android-request-1" or "response_timestamp" not in wrapped:
            raise AssertionError(f"request wrapper mismatch: {wrapped}")
        return {
            "missing_scene_code": missing_body.get("error_code"),
            "unknown_scene_code": unknown_body.get("error_code"),
            "invalid_dialogue_code": invalid_body.get("error_code"),
        }

    steps.append(_run_step("error_and_request_id_contract", check_error_contract))

    def check_logs() -> dict[str, Any]:
        events = backend.latest_logs(limit=20).get("events", [])
        names = [event.get("event") for event in events if isinstance(event, dict)]
        required = {"guide_play_started", "dialogue_started", "dialogue_stopped"}
        if not required.issubset(set(names)):
            raise AssertionError(f"control log lacks required events: {names}")
        return {"event_count": len(events), "required_events": sorted(required)}

    steps.append(_run_step("control_log_contract", check_logs))

    return _report(workspace, repo_root, "backend_dry_run_contract", steps, artifacts={"control_log": str(backend.logger.path)})


def build_http_smoke_report(
    workspace: Path,
    repo_root: Path,
    *,
    base_url: str,
    exercise_controls: bool = False,
) -> ControlServiceAcceptanceReport:
    client = VoiceControlHttpClient(base_url)
    steps: list[ControlServiceStep] = []
    context: dict[str, Any] = {}

    def assert_http_ok(name: str, result: HttpResult) -> dict[str, Any]:
        if not result.ok:
            raise AssertionError(f"{name} failed: status={result.status} body={result.body}")
        return {"http_status": result.status, "request_id": result.body.get("request_id")}

    def check_health() -> dict[str, Any]:
        result = client.get("/health")
        details = assert_http_ok("health", result)
        details["service"] = result.body.get("service")
        return details

    steps.append(_run_step("http_health", check_health))

    def check_scenes_and_status() -> dict[str, Any]:
        scenes_result = client.get("/guide/scenes")
        status_result = client.get("/voice/status")
        assert_http_ok("scenes", scenes_result)
        assert_http_ok("status", status_result)
        scenes = scenes_result.body.get("scenes", [])
        if not isinstance(scenes, list) or not scenes:
            raise AssertionError(f"scenes must be a non-empty list: {scenes_result.body}")
        audio_file_count = sum(1 for scene in scenes if isinstance(scene, dict) and scene.get("audio_file"))
        audio_ready_count = sum(1 for scene in scenes if isinstance(scene, dict) and scene.get("audio_file") and scene.get("audio_ready"))
        if audio_file_count and audio_ready_count != audio_file_count:
            raise AssertionError(f"not all configured guide audio files are ready: {audio_ready_count}/{audio_file_count}")
        context["scene_id"] = scenes[0].get("id")
        return {"scene_count": len(scenes), "audio_ready_count": audio_ready_count, "state": status_result.body.get("state")}

    steps.append(_run_step("http_scenes_and_status", check_scenes_and_status))

    if exercise_controls:
        def check_control_flow() -> dict[str, Any]:
            scene_id = str(context.get("scene_id") or "")
            play = client.post("/guide/play", {"scene_id": scene_id})
            assert_http_ok("guide play", play)
            conflict = client.post("/voice/dialogue/start", {"max_turns": 1})
            if conflict.status != 409 or conflict.body.get("error_code") != "guide_playing":
                raise AssertionError(f"expected guide_playing conflict: {conflict}")
            toggle = client.post("/voice/dialogue/toggle", {"force": True, "max_turns": 1, "max_seconds": 30})
            assert_http_ok("dialogue toggle", toggle)
            stop_all = client.post("/voice/stop", {})
            assert_http_ok("stop all", stop_all)
            return {"scene_id": scene_id, "final_state": stop_all.body.get("state")}

        steps.append(_run_step("http_control_flow", check_control_flow))

    return _report(workspace, repo_root, "http_smoke", steps, base_url=base_url)


def build_embedded_http_report(workspace: Path, repo_root: Path) -> ControlServiceAcceptanceReport:
    workspace = workspace.resolve()
    repo_root = repo_root.resolve()
    try:
        backend = VoiceControlBackend(workspace, repo_root, dry_run=True)
        server = create_server(backend, "127.0.0.1", 0)
    except Exception as exc:
        return _report(
            workspace,
            repo_root,
            "embedded_http_dry_run",
            [_step_fail("embedded_http_server_start", f"{type(exc).__name__}: {exc}")],
        )
    host, port = server.server_address
    thread = threading.Thread(target=server.serve_forever, daemon=True)
    thread.start()
    try:
        report = build_http_smoke_report(
            workspace,
            repo_root,
            base_url=f"http://{host}:{port}",
            exercise_controls=True,
        )
        report.mode = "embedded_http_dry_run"
        report.artifacts["control_log"] = str(backend.logger.path)
        return report
    finally:
        server.shutdown()
        server.server_close()
        thread.join(timeout=2)


def _report(
    workspace: Path,
    repo_root: Path,
    mode: str,
    steps: list[ControlServiceStep],
    *,
    base_url: str | None = None,
    artifacts: dict[str, str] | None = None,
) -> ControlServiceAcceptanceReport:
    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return ControlServiceAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        mode=mode,
        steps=steps,
        base_url=base_url,
        artifacts=artifacts or {},
    )


def render_markdown(report: ControlServiceAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Control Service Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- Mode: `{report.mode}`",
    ]
    if report.base_url:
        lines.append(f"- Base URL: `{report.base_url}`")
    lines.extend(
        [
            "",
            "## Steps",
            "",
            "| Step | Status | Error |",
            "| --- | --- | --- |",
        ]
    )
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | `{step.error or ''}` |")
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for name, path in report.artifacts.items():
            lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "control_service_acceptance" / stamp


def write_report(report: ControlServiceAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate an acceptance report for the Android voice-control HTTP contract.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--base-url", default="", help="Run HTTP smoke checks against an already running service.")
    parser.add_argument("--embedded-http", action="store_true", help="Start an in-process dry-run HTTP server and exercise the Android endpoints.")
    parser.add_argument("--exercise-controls", action="store_true", help="With --base-url, also issue play/toggle/stop requests. Use only against --dry-run or a controlled hardware setup.")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    if args.embedded_http:
        report = build_embedded_http_report(workspace, repo_root)
    elif args.base_url:
        report = build_http_smoke_report(workspace, repo_root, base_url=args.base_url, exercise_controls=args.exercise_controls)
    else:
        report = build_backend_report(workspace, repo_root)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Control service acceptance status: {report.status}")
        print(f"Mode: {report.mode}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
