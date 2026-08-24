from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .action_adapters import JsonlHandoffDogAdapter
from .action_fsm import ActionFSM, ActionIntent, ActionRegistry
from .action_handoff import append_result, read_cursor, read_handoff_events, write_cursor
from .config import load_config_set


@dataclass
class HandoffAcceptanceStep:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class HandoffAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    run_dir: str
    steps: list[HandoffAcceptanceStep]
    artifacts: dict[str, str] = field(default_factory=dict)


def _step_ok(name: str, **details: Any) -> HandoffAcceptanceStep:
    return HandoffAcceptanceStep(name=name, status="ok", details=details)


def _step_fail(name: str, error: str, **details: Any) -> HandoffAcceptanceStep:
    return HandoffAcceptanceStep(name=name, status="fail", details=details, error=error)


def _read_jsonl(path: Path) -> list[dict[str, Any]]:
    if not path.exists():
        return []
    rows: list[dict[str, Any]] = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            if line.strip():
                rows.append(json.loads(line))
    return rows


def build_report(workspace: Path, *, run_dir: Path | None = None) -> HandoffAcceptanceReport:
    workspace = workspace.resolve()
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    run_dir = run_dir or workspace / "logs" / "handoff_acceptance" / stamp
    run_dir.mkdir(parents=True, exist_ok=True)

    handoff_path = run_dir / "actions.jsonl"
    cursor_path = run_dir / "cursor.txt"
    result_path = run_dir / "results.jsonl"
    steps: list[HandoffAcceptanceStep] = []

    try:
        configs = load_config_set(workspace)
        registry = ActionRegistry(configs["actions"])
        adapter = JsonlHandoffDogAdapter(handoff_path)
        fsm = ActionFSM(registry, adapter)
        steps.append(_step_ok("load_registry", action_count=len(registry.actions)))
    except Exception as exc:
        steps.append(_step_fail("load_registry", f"{type(exc).__name__}: {exc}"))
        return _report(workspace, run_dir, handoff_path, cursor_path, result_path, steps)

    try:
        decision = fsm.submit_intent(ActionIntent("stop", {}))
        events = read_handoff_events(handoff_path)
        if decision.status != "executed" or len(events) != 1 or events[0].payload.get("intent", {}).get("name") != "stop":
            raise AssertionError(f"unexpected stop handoff state: decision={decision.to_log_dict()}, events={len(events)}")
        steps.append(
            _step_ok(
                "direct_stop_queues",
                decision=decision.to_log_dict(),
                handoff_line=events[0].line_number,
            )
        )
    except Exception as exc:
        steps.append(_step_fail("direct_stop_queues", f"{type(exc).__name__}: {exc}"))

    try:
        before_count = len(read_handoff_events(handoff_path))
        pending = fsm.submit_intent(ActionIntent("move_forward", {"duration_s": 1.0, "speed": 0.15}))
        after_pending_count = len(read_handoff_events(handoff_path))
        confirmed = fsm.handle_user_text("确认执行")
        after_confirm_events = read_handoff_events(handoff_path)
        if pending.status != "needs_confirmation":
            raise AssertionError(f"move_forward did not require confirmation: {pending.to_log_dict()}")
        if after_pending_count != before_count:
            raise AssertionError("move_forward queued before confirmation")
        if confirmed.status != "executed" or len(after_confirm_events) != before_count + 1:
            raise AssertionError(f"move_forward did not queue after confirmation: {confirmed.to_log_dict()}")
        last_intent = after_confirm_events[-1].payload.get("intent", {})
        if last_intent.get("name") != "move_forward":
            raise AssertionError(f"unexpected confirmed handoff intent: {last_intent}")
        steps.append(
            _step_ok(
                "confirmed_motion_queues_once",
                pending=pending.to_log_dict(),
                confirmed=confirmed.to_log_dict(),
                handoff_line=after_confirm_events[-1].line_number,
            )
        )
    except Exception as exc:
        steps.append(_step_fail("confirmed_motion_queues_once", f"{type(exc).__name__}: {exc}"))

    try:
        cursor_before = read_cursor(cursor_path)
        events = read_handoff_events(handoff_path, after_line=cursor_before)
        for event in events:
            append_result(result_path, event, status="simulated_bridge_ack")
        if events:
            write_cursor(cursor_path, events[-1].line_number)
        results = _read_jsonl(result_path)
        cursor_after = read_cursor(cursor_path)
        if len(results) != len(events):
            raise AssertionError(f"expected {len(events)} result rows, got {len(results)}")
        if events and cursor_after != events[-1].line_number:
            raise AssertionError(f"cursor did not advance to last event: {cursor_after}")
        steps.append(
            _step_ok(
                "bridge_consumes_and_acks",
                consumed=len(events),
                result_rows=len(results),
                cursor_before=cursor_before,
                cursor_after=cursor_after,
            )
        )
    except Exception as exc:
        steps.append(_step_fail("bridge_consumes_and_acks", f"{type(exc).__name__}: {exc}"))

    return _report(workspace, run_dir, handoff_path, cursor_path, result_path, steps)


def _report(
    workspace: Path,
    run_dir: Path,
    handoff_path: Path,
    cursor_path: Path,
    result_path: Path,
    steps: list[HandoffAcceptanceStep],
) -> HandoffAcceptanceReport:
    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return HandoffAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status=status,
        run_dir=str(run_dir),
        steps=steps,
        artifacts={
            "handoff_log": str(handoff_path),
            "cursor": str(cursor_path),
            "result_log": str(result_path),
        },
    )


def render_markdown(report: HandoffAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Handoff Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Run dir: `{report.run_dir}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Error |",
        "| --- | --- | --- |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | `{step.error or ''}` |")
    lines.extend(["", "## Artifacts", ""])
    for name, path in report.artifacts.items():
        lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "handoff_acceptance" / stamp


def write_report(report: HandoffAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run a local JSONL handoff bridge acceptance exercise.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    report = build_report(workspace)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Handoff acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
