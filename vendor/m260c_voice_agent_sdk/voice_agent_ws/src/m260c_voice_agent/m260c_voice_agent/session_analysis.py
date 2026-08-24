from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any


@dataclass
class SessionTurnSummary:
    line_number: int
    turn_id: int | None
    has_transcript: bool
    has_assistant: bool
    has_error: bool
    has_qwen_events: bool
    qwen_event_count: int
    audio_file: str | None = None
    rms: float | None = None
    voiced_pct: float | None = None
    tool_name: str | None = None
    action_status: str | None = None
    image_status: str | None = None
    error: str | None = None


@dataclass
class SessionAnalysisReport:
    timestamp: str
    session_path: str
    status: str
    total_turns: int
    transcript_turns: int
    assistant_turns: int
    qwen_event_turns: int
    error_turns: int
    action_turns: int
    image_turns: int
    audio_metric_turns: int
    avg_rms: float | None
    avg_voiced_pct: float | None
    live_qwen_candidate: bool
    issues: list[str] = field(default_factory=list)
    turns: list[SessionTurnSummary] = field(default_factory=list)
    parse_errors: list[str] = field(default_factory=list)


def latest_session_path(workspace: Path) -> Path | None:
    candidates = sorted((workspace / "logs" / "voice_agent").glob("*/session.jsonl"))
    return candidates[-1] if candidates else None


def read_session_jsonl(path: Path) -> tuple[list[dict[str, Any]], list[str]]:
    records: list[dict[str, Any]] = []
    parse_errors: list[str] = []
    with path.open(encoding="utf-8") as handle:
        for line_number, line in enumerate(handle, 1):
            if not line.strip():
                continue
            try:
                record = json.loads(line)
            except json.JSONDecodeError as exc:
                parse_errors.append(f"line {line_number}: {exc}")
                continue
            if isinstance(record, dict):
                record["_line_number"] = line_number
                records.append(record)
            else:
                parse_errors.append(f"line {line_number}: expected object, got {type(record).__name__}")
    return records, parse_errors


def _nonempty(value: Any) -> bool:
    return isinstance(value, str) and bool(value.strip())


def _metric(record: dict[str, Any], name: str) -> float | None:
    metrics = record.get("audio_metrics")
    if not isinstance(metrics, dict):
        return None
    value = metrics.get(name)
    if isinstance(value, (int, float)):
        return float(value)
    return None


def _average(values: list[float]) -> float | None:
    if not values:
        return None
    return round(sum(values) / len(values), 3)


def _tool_name(record: dict[str, Any]) -> str | None:
    tool_call = record.get("tool_call")
    if isinstance(tool_call, dict) and isinstance(tool_call.get("name"), str):
        return tool_call["name"]
    return None


def _action_status(record: dict[str, Any]) -> str | None:
    result = record.get("action_result")
    if isinstance(result, dict) and isinstance(result.get("status"), str):
        return result["status"]
    return None


def analyze_session(path: Path, *, min_turns: int = 1, require_qwen: bool = False) -> SessionAnalysisReport:
    records, parse_errors = read_session_jsonl(path)
    turns: list[SessionTurnSummary] = []
    rms_values: list[float] = []
    voiced_values: list[float] = []

    for record in records:
        qwen_events = record.get("qwen_event_types")
        qwen_event_count = len(qwen_events) if isinstance(qwen_events, list) else 0
        rms = _metric(record, "rms")
        voiced_pct = _metric(record, "voiced_pct")
        if rms is not None:
            rms_values.append(rms)
        if voiced_pct is not None:
            voiced_values.append(voiced_pct)

        turns.append(
            SessionTurnSummary(
                line_number=int(record.get("_line_number", 0)),
                turn_id=record.get("turn_id") if isinstance(record.get("turn_id"), int) else None,
                has_transcript=_nonempty(record.get("input_transcript")),
                has_assistant=_nonempty(record.get("assistant_text")),
                has_error=_nonempty(record.get("error")),
                has_qwen_events=qwen_event_count > 0,
                qwen_event_count=qwen_event_count,
                audio_file=record.get("audio_file") if isinstance(record.get("audio_file"), str) else None,
                rms=rms,
                voiced_pct=voiced_pct,
                tool_name=_tool_name(record),
                action_status=_action_status(record),
                image_status=record.get("image_status") if isinstance(record.get("image_status"), str) else None,
                error=record.get("error") if isinstance(record.get("error"), str) else None,
            )
        )

    total_turns = len(turns)
    transcript_turns = sum(1 for turn in turns if turn.has_transcript)
    assistant_turns = sum(1 for turn in turns if turn.has_assistant)
    qwen_event_turns = sum(1 for turn in turns if turn.has_qwen_events)
    error_turns = sum(1 for turn in turns if turn.has_error)
    action_turns = sum(1 for turn in turns if turn.tool_name or turn.action_status)
    image_turns = sum(1 for turn in turns if turn.image_status)
    audio_metric_turns = sum(1 for turn in turns if turn.rms is not None or turn.voiced_pct is not None)
    live_qwen_candidate = qwen_event_turns > 0 and transcript_turns > 0 and assistant_turns > 0

    fail_issues: list[str] = []
    warn_issues: list[str] = []
    if parse_errors:
        fail_issues.append("session JSONL contains parse errors")
    if total_turns == 0:
        fail_issues.append("session contains no turns")
    if total_turns < min_turns:
        fail_issues.append(f"session has {total_turns} turns, below required minimum {min_turns}")
    if require_qwen and qwen_event_turns == 0:
        fail_issues.append("required Qwen realtime evidence is absent: no qwen_event_types were logged")
    if transcript_turns == 0:
        warn_issues.append("no input transcripts were logged")
    if assistant_turns == 0:
        warn_issues.append("no assistant responses were logged")
    if error_turns:
        warn_issues.append(f"{error_turns} turn(s) logged errors")
    if audio_metric_turns == 0:
        warn_issues.append("no audio metrics were logged")
    if qwen_event_turns == 0:
        warn_issues.append("no Qwen realtime event traces were logged")

    status = "fail" if fail_issues else "warn" if warn_issues else "ok"
    return SessionAnalysisReport(
        timestamp=datetime.now().astimezone().isoformat(),
        session_path=str(path),
        status=status,
        total_turns=total_turns,
        transcript_turns=transcript_turns,
        assistant_turns=assistant_turns,
        qwen_event_turns=qwen_event_turns,
        error_turns=error_turns,
        action_turns=action_turns,
        image_turns=image_turns,
        audio_metric_turns=audio_metric_turns,
        avg_rms=_average(rms_values),
        avg_voiced_pct=_average(voiced_values),
        live_qwen_candidate=live_qwen_candidate,
        issues=fail_issues + warn_issues,
        turns=turns,
        parse_errors=parse_errors,
    )


def render_markdown(report: SessionAnalysisReport) -> str:
    lines = [
        "# M260C Voice Agent Session Analysis Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Session: `{report.session_path}`",
        f"- Status: `{report.status}`",
        f"- Live Qwen candidate: `{str(report.live_qwen_candidate).lower()}`",
        "",
        "## Summary",
        "",
        "| Metric | Value |",
        "| --- | ---: |",
        f"| Total turns | {report.total_turns} |",
        f"| Transcript turns | {report.transcript_turns} |",
        f"| Assistant turns | {report.assistant_turns} |",
        f"| Qwen event turns | {report.qwen_event_turns} |",
        f"| Error turns | {report.error_turns} |",
        f"| Action turns | {report.action_turns} |",
        f"| Image turns | {report.image_turns} |",
        f"| Audio metric turns | {report.audio_metric_turns} |",
        f"| Average RMS | {report.avg_rms if report.avg_rms is not None else 'n/a'} |",
        f"| Average voiced percent | {report.avg_voiced_pct if report.avg_voiced_pct is not None else 'n/a'} |",
        "",
    ]
    if report.issues:
        lines.extend(["## Issues", ""])
        for issue in report.issues:
            lines.append(f"- {issue}")
        lines.append("")
    if report.parse_errors:
        lines.extend(["## Parse Errors", ""])
        for error in report.parse_errors:
            lines.append(f"- {error}")
        lines.append("")
    lines.extend(
        [
            "## Turns",
            "",
            "| Line | Turn | Transcript | Assistant | Qwen events | RMS | Voiced % | Tool | Action | Image | Error |",
            "| ---: | ---: | --- | --- | ---: | ---: | ---: | --- | --- | --- | --- |",
        ]
    )
    for turn in report.turns:
        lines.append(
            "| "
            f"{turn.line_number} | "
            f"{turn.turn_id if turn.turn_id is not None else ''} | "
            f"{'yes' if turn.has_transcript else 'no'} | "
            f"{'yes' if turn.has_assistant else 'no'} | "
            f"{turn.qwen_event_count} | "
            f"{turn.rms if turn.rms is not None else ''} | "
            f"{turn.voiced_pct if turn.voiced_pct is not None else ''} | "
            f"{turn.tool_name or ''} | "
            f"{turn.action_status or ''} | "
            f"{turn.image_status or ''} | "
            f"{'yes' if turn.has_error else 'no'} |"
        )
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "session_analysis" / stamp


def write_report(report: SessionAnalysisReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Analyze an M260C voice-agent session.jsonl file.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--session", default="", help="Path to a session.jsonl file. Defaults to latest workspace log.")
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--min-turns", type=int, default=1)
    parser.add_argument("--require-qwen", action="store_true", help="Fail when Qwen realtime event traces are absent.")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    if args.session:
        session_path = Path(args.session).expanduser().resolve()
    else:
        latest = latest_session_path(workspace)
        if latest is None:
            print(f"No session.jsonl files found below {workspace / 'logs' / 'voice_agent'}")
            return 1
        session_path = latest.resolve()

    report = analyze_session(session_path, min_turns=args.min_turns, require_qwen=args.require_qwen)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Session analysis status: {report.status}")
        print(f"Live Qwen candidate: {str(report.live_qwen_candidate).lower()}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")

    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
