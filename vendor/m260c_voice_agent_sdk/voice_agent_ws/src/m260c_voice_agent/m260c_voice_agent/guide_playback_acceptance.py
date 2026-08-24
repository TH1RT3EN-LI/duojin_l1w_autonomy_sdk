from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .config import resolve_workspace
from .voice_control_service import GuideSceneRegistry


@dataclass
class GuidePlaybackSceneResult:
    scene_id: str
    title: str
    required: bool
    status: str
    started_at: str | None = None
    finished_at: str | None = None
    returncode: int | None = None
    request_id: str | None = None
    audio_file: str | None = None
    error: str | None = None


@dataclass
class GuidePlaybackAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    control_log: str
    required_scenes: list[str]
    scene_results: list[GuidePlaybackSceneResult]
    artifacts: dict[str, str] = field(default_factory=dict)


def read_events(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    events: list[dict[str, Any]] = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            if not line.strip():
                continue
            try:
                payload = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(payload, dict):
                events.append(payload)
    return events


def build_report(workspace: Path, *, required_scenes: list[str] | None = None, control_log: Path | None = None) -> GuidePlaybackAcceptanceReport:
    workspace = workspace.resolve()
    registry = GuideSceneRegistry.load(workspace)
    scene_public = {scene["id"]: scene for scene in registry.list_public(workspace)}
    if required_scenes is None:
        required_scenes = list(scene_public)
    control_log = control_log or workspace / "logs" / "control_service" / "events.jsonl"
    events = read_events(control_log)
    scene_results = [
        _scene_result(scene_id, scene_public.get(scene_id, {}), events, required=True)
        for scene_id in required_scenes
    ]
    extra_scenes = sorted(set(scene_public) - set(required_scenes))
    scene_results.extend(
        _scene_result(scene_id, scene_public.get(scene_id, {}), events, required=False)
        for scene_id in extra_scenes
    )
    status = _overall_status(scene_results)
    return GuidePlaybackAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status=status,
        control_log=str(control_log),
        required_scenes=list(required_scenes),
        scene_results=scene_results,
        artifacts={"control_log": str(control_log)},
    )


def _scene_result(scene_id: str, scene: dict[str, Any], events: list[dict[str, Any]], *, required: bool) -> GuidePlaybackSceneResult:
    starts = [
        event
        for event in events
        if event.get("event") == "guide_play_started"
        and isinstance(event.get("details"), dict)
        and event["details"].get("scene_id") == scene_id
        and event["details"].get("dry_run") is False
    ]
    if not starts:
        return GuidePlaybackSceneResult(
            scene_id=scene_id,
            title=str(scene.get("title", "")),
            required=required,
            status="missing" if required else "not_checked",
            error="No non-dry-run guide_play_started event found." if required else None,
        )
    latest_start = starts[-1]
    start_time = str(latest_start.get("timestamp", ""))
    request_id = str(latest_start.get("details", {}).get("request_id", "") or "")
    finishes = [
        event
        for event in events
        if event.get("event") == "guide_play_finished"
        and isinstance(event.get("details"), dict)
        and event["details"].get("scene_id") == scene_id
        and str(event.get("timestamp", "")) >= start_time
    ]
    if not finishes:
        return GuidePlaybackSceneResult(
            scene_id=scene_id,
            title=str(scene.get("title", "")),
            required=required,
            status="fail",
            started_at=start_time,
            request_id=request_id or None,
            audio_file=str(latest_start.get("details", {}).get("audio_file", "") or "") or None,
            error="No guide_play_finished event found after the latest non-dry-run start.",
        )
    latest_finish = finishes[-1]
    returncode = _int_or_none(latest_finish.get("details", {}).get("returncode"))
    status = "ok" if returncode == 0 else "fail"
    return GuidePlaybackSceneResult(
        scene_id=scene_id,
        title=str(scene.get("title", "")),
        required=required,
        status=status,
        started_at=start_time,
        finished_at=str(latest_finish.get("timestamp", "")),
        returncode=returncode,
        request_id=request_id or None,
        audio_file=str(latest_start.get("details", {}).get("audio_file", "") or "") or None,
        error=None if status == "ok" else f"guide_play_finished returncode was {returncode}",
    )


def _overall_status(results: list[GuidePlaybackSceneResult]) -> str:
    required = [result for result in results if result.required]
    if any(result.status == "fail" for result in required):
        return "fail"
    if any(result.status == "missing" for result in required):
        return "incomplete"
    return "ok"


def _int_or_none(value: Any) -> int | None:
    try:
        return int(value)
    except (TypeError, ValueError):
        return None


def render_markdown(report: GuidePlaybackAcceptanceReport) -> str:
    lines = [
        "# M260C Guide Playback Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Control log: `{report.control_log}`",
        f"- Required scenes: `{', '.join(report.required_scenes)}`",
        "",
        "## Scene Results",
        "",
        "| Scene | Required | Status | Return code | Started | Finished | Error |",
        "| --- | --- | --- | ---: | --- | --- | --- |",
    ]
    for result in report.scene_results:
        lines.append(
            "| "
            f"`{result.scene_id}` | "
            f"`{str(result.required).lower()}` | "
            f"`{result.status}` | "
            f"{'' if result.returncode is None else result.returncode} | "
            f"`{result.started_at or ''}` | "
            f"`{result.finished_at or ''}` | "
            f"{result.error or ''} |"
        )
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for name, path in report.artifacts.items():
            lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    return workspace / "reports" / "guide_playback_acceptance" / stamp


def write_report(report: GuidePlaybackAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate non-dry-run guide playback evidence from the HTTP control log.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--control-log", default="")
    parser.add_argument("--required-scene", action="append", default=[], help="Scene ID required for this report. Repeat for multiple scenes. Defaults to all configured scenes.")
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    control_log = Path(args.control_log).expanduser().resolve() if args.control_log else None
    report = build_report(workspace, required_scenes=args.required_scene or None, control_log=control_log)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Guide playback acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status in {"fail", "incomplete"} else 0


if __name__ == "__main__":
    raise SystemExit(main())
