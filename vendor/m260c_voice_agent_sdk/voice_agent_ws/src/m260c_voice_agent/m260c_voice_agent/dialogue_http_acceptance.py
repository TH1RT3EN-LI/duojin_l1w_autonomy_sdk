from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .config import resolve_workspace
from .session_analysis import SessionAnalysisReport, analyze_session, render_markdown as render_session_markdown


@dataclass
class DialogueHttpAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    control_log: str
    min_turns: int
    require_qwen: bool
    started_at: str | None
    ended_at: str | None
    end_event: str | None
    session_path: str | None
    request_id: str | None = None
    command: list[str] = field(default_factory=list)
    session_report: SessionAnalysisReport | None = None
    issues: list[str] = field(default_factory=list)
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


def build_report(
    workspace: Path,
    *,
    control_log: Path | None = None,
    min_turns: int = 2,
    require_qwen: bool = True,
) -> DialogueHttpAcceptanceReport:
    workspace = workspace.resolve()
    control_log = control_log or workspace / "logs" / "control_service" / "events.jsonl"
    events = read_events(control_log)
    artifacts = {"control_log": str(control_log)}
    starts = [
        event
        for event in events
        if event.get("event") == "dialogue_started"
        and isinstance(event.get("details"), dict)
        and event["details"].get("dry_run") is False
    ]
    if not starts:
        return DialogueHttpAcceptanceReport(
            timestamp=datetime.now().astimezone().isoformat(),
            workspace=str(workspace),
            status="missing",
            control_log=str(control_log),
            min_turns=min_turns,
            require_qwen=require_qwen,
            started_at=None,
            ended_at=None,
            end_event=None,
            session_path=None,
            issues=["No non-dry-run dialogue_started event found in the HTTP control log."],
            artifacts=artifacts,
        )

    latest_start = starts[-1]
    started_at = str(latest_start.get("timestamp", ""))
    details = latest_start.get("details", {})
    command = details.get("command") if isinstance(details.get("command"), list) else []
    request_id = str(details.get("request_id", "") or "") or None
    end = _latest_dialogue_end_after(events, started_at)
    if end is None:
        return DialogueHttpAcceptanceReport(
            timestamp=datetime.now().astimezone().isoformat(),
            workspace=str(workspace),
            status="incomplete",
            control_log=str(control_log),
            min_turns=min_turns,
            require_qwen=require_qwen,
            started_at=started_at,
            ended_at=None,
            end_event=None,
            session_path=None,
            request_id=request_id,
            command=[str(item) for item in command],
            issues=["No dialogue_finished or dialogue_stopped event found after the latest non-dry-run dialogue start."],
            artifacts=artifacts,
        )

    end_details = end.get("details", {}) if isinstance(end.get("details"), dict) else {}
    session_path = _first_nonempty(
        end_details.get("session_path"),
        _session_path_from_stdout_log(end_details.get("stdout_log")),
    )
    session_report: SessionAnalysisReport | None = None
    issues: list[str] = []
    status = "ok"
    if not session_path:
        status = "incomplete"
        issues.append("Dialogue ended but no session_path was recorded.")
    else:
        session = Path(str(session_path)).expanduser()
        if not session.is_absolute():
            session = workspace / session
        artifacts["session_path"] = str(session)
        if not session.exists():
            status = "fail"
            issues.append(f"Recorded session_path does not exist: {session}")
        else:
            session_report = analyze_session(session, min_turns=min_turns, require_qwen=require_qwen)
            if session_report.status == "fail":
                status = "fail"
            elif session_report.status == "warn" and status != "fail":
                status = "warn"
            issues.extend(session_report.issues)

    return DialogueHttpAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status=status,
        control_log=str(control_log),
        min_turns=min_turns,
        require_qwen=require_qwen,
        started_at=started_at,
        ended_at=str(end.get("timestamp", "")),
        end_event=str(end.get("event", "")),
        session_path=str(session_path) if session_path else None,
        request_id=request_id,
        command=[str(item) for item in command],
        session_report=session_report,
        issues=issues,
        artifacts=artifacts,
    )


def _latest_dialogue_end_after(events: list[dict[str, Any]], started_at: str) -> dict[str, Any] | None:
    ends = [
        event
        for event in events
        if event.get("event") in {"dialogue_finished", "dialogue_stopped"}
        and str(event.get("timestamp", "")) >= started_at
    ]
    return ends[-1] if ends else None


def _session_path_from_stdout_log(value: Any) -> str | None:
    if not isinstance(value, str) or not value:
        return None
    path = Path(value).expanduser()
    if not path.exists():
        return None
    text = path.read_text(encoding="utf-8", errors="replace")
    for line in text.splitlines():
        if "Log:" not in line:
            continue
        candidate = line.split("Log:", 1)[1].strip()
        if candidate.endswith("session.jsonl"):
            return candidate
    return None


def _first_nonempty(*values: Any) -> str | None:
    for value in values:
        if isinstance(value, str) and value.strip():
            return value.strip()
    return None


def render_markdown(report: DialogueHttpAcceptanceReport) -> str:
    lines = [
        "# M260C Dialogue HTTP Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Control log: `{report.control_log}`",
        f"- Min turns: `{report.min_turns}`",
        f"- Require Qwen: `{str(report.require_qwen).lower()}`",
        f"- Started: `{report.started_at or 'n/a'}`",
        f"- Ended: `{report.ended_at or 'n/a'}`",
        f"- End event: `{report.end_event or 'n/a'}`",
        f"- Session: `{report.session_path or 'n/a'}`",
    ]
    if report.command:
        lines.extend(["", "## Command", "", "```text", " ".join(report.command), "```"])
    if report.session_report:
        lines.extend(["", "## Session Summary", ""])
        lines.extend(
            [
                f"- Session status: `{report.session_report.status}`",
                f"- Total turns: `{report.session_report.total_turns}`",
                f"- Transcript turns: `{report.session_report.transcript_turns}`",
                f"- Assistant turns: `{report.session_report.assistant_turns}`",
                f"- Qwen event turns: `{report.session_report.qwen_event_turns}`",
                f"- Error turns: `{report.session_report.error_turns}`",
                f"- Live Qwen candidate: `{str(report.session_report.live_qwen_candidate).lower()}`",
            ]
        )
    if report.issues:
        lines.extend(["", "## Issues", ""])
        for issue in report.issues:
            lines.append(f"- {issue}")
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for name, path in report.artifacts.items():
            lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    return workspace / "reports" / "dialogue_http_acceptance" / stamp


def write_report(report: DialogueHttpAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    if report.session_report:
        (output_dir / "session_report.md").write_text(render_session_markdown(report.session_report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate non-dry-run dialogue evidence triggered through the HTTP control service.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--control-log", default="")
    parser.add_argument("--min-turns", type=int, default=2)
    parser.add_argument("--no-require-qwen", action="store_true")
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    control_log = Path(args.control_log).expanduser().resolve() if args.control_log else None
    report = build_report(
        workspace,
        control_log=control_log,
        min_turns=max(1, args.min_turns),
        require_qwen=not args.no_require_qwen,
    )
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Dialogue HTTP acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 0 if report.status == "ok" else 1


if __name__ == "__main__":
    raise SystemExit(main())
