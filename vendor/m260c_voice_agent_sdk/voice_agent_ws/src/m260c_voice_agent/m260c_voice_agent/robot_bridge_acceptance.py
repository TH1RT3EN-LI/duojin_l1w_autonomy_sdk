from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .action_handoff import HandoffEvent, default_paths, read_handoff_events


SUCCESS_STATUSES = {"executed", "succeeded", "success", "ok", "completed"}


@dataclass
class BridgeResult:
    line_number: int
    payload: dict[str, Any]


@dataclass
class RobotBridgeCheck:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class RobotBridgeAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    handoff_log: str
    result_log: str
    checks: list[RobotBridgeCheck]
    proven_actions: list[str] = field(default_factory=list)


def read_bridge_results(path: str | Path) -> list[BridgeResult]:
    result_path = Path(path)
    if not result_path.exists():
        return []
    results: list[BridgeResult] = []
    with result_path.open(encoding="utf-8") as handle:
        for line_number, raw_line in enumerate(handle, 1):
            line = raw_line.strip()
            if not line:
                continue
            try:
                payload = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(f"Invalid JSON at {result_path}:{line_number}: {exc}") from exc
            if not isinstance(payload, dict):
                raise ValueError(f"Invalid bridge result at {result_path}:{line_number}: expected object")
            results.append(BridgeResult(line_number=line_number, payload=payload))
    return results


def _check(name: str, ok: bool, error: str | None = None, **details: Any) -> RobotBridgeCheck:
    return RobotBridgeCheck(name=name, status="ok" if ok else "fail", details=details, error=None if ok else error)


def _intent_name(payload: dict[str, Any]) -> str | None:
    intent = payload.get("intent")
    if isinstance(intent, dict) and isinstance(intent.get("name"), str):
        return intent["name"]
    action = payload.get("action")
    return action if isinstance(action, str) else None


def _is_simulated(payload: dict[str, Any]) -> bool:
    status = str(payload.get("status", "")).lower()
    bridge_id = str(payload.get("bridge_id", "")).lower()
    source = str(payload.get("source", "")).lower()
    return "simulated" in status or "simulated" in bridge_id or source == "simulated"


def build_report(
    workspace: Path,
    *,
    handoff_log: Path | None = None,
    result_log: Path | None = None,
    required_actions: list[str] | None = None,
) -> RobotBridgeAcceptanceReport:
    workspace = workspace.resolve()
    default_handoff, _cursor, default_results = default_paths(workspace)
    handoff_log = handoff_log or default_handoff
    result_log = result_log or default_results
    required_actions = required_actions or ["stop"]

    checks: list[RobotBridgeCheck] = []
    proven_actions: list[str] = []
    try:
        events = read_handoff_events(handoff_log)
        results = read_bridge_results(result_log)
    except Exception as exc:
        checks.append(_check("read_logs", False, f"{type(exc).__name__}: {exc}"))
        return _report(workspace, handoff_log, result_log, checks, proven_actions)

    checks.append(_check("read_logs", True, handoff_events=len(events), bridge_results=len(results)))
    if not events:
        checks.append(_check("handoff_events_present", False, "No handoff events found.", handoff_log=str(handoff_log)))
    else:
        checks.append(_check("handoff_events_present", True, handoff_events=len(events)))
    if not results:
        checks.append(_check("bridge_results_present", False, "No bridge result rows found.", result_log=str(result_log)))
    else:
        checks.append(_check("bridge_results_present", True, bridge_results=len(results)))

    events_by_line = {event.line_number: event for event in events}
    results_by_line: dict[int, list[BridgeResult]] = {}
    for result in results:
        handoff_line = result.payload.get("handoff_line")
        if isinstance(handoff_line, int):
            results_by_line.setdefault(handoff_line, []).append(result)

    for action_name in required_actions:
        matching_events = [
            event for event in events if isinstance(event.payload.get("intent"), dict) and event.payload["intent"].get("name") == action_name
        ]
        if not matching_events:
            checks.append(_check(f"action_{action_name}_handoff", False, f"No handoff event found for required action {action_name}."))
            continue
        action_proven = False
        action_errors: list[str] = []
        for event in matching_events:
            line_results = results_by_line.get(event.line_number, [])
            if not line_results:
                action_errors.append(f"handoff line {event.line_number} has no bridge result")
                continue
            for result in line_results:
                ok, error = validate_result_for_event(event, result)
                if ok:
                    action_proven = True
                    proven_actions.append(action_name)
                    break
                action_errors.append(f"result line {result.line_number}: {error}")
            if action_proven:
                break
        checks.append(
            _check(
                f"action_{action_name}_executed_by_real_bridge",
                action_proven,
                "; ".join(action_errors) if action_errors else f"Required action {action_name} was not proven.",
                matching_handoff_lines=[event.line_number for event in matching_events],
            )
        )

    for result in results:
        handoff_line = result.payload.get("handoff_line")
        if isinstance(handoff_line, int) and handoff_line in events_by_line:
            continue
        checks.append(
            _check(
                f"result_line_{result.line_number}_matches_handoff",
                False,
                f"Bridge result references unknown handoff_line={handoff_line!r}.",
            )
        )

    return _report(workspace, handoff_log, result_log, checks, sorted(set(proven_actions)))


def validate_result_for_event(event: HandoffEvent, result: BridgeResult) -> tuple[bool, str | None]:
    payload = result.payload
    if payload.get("handoff_line") != event.line_number:
        return False, f"expected handoff_line {event.line_number}, got {payload.get('handoff_line')!r}"
    if _is_simulated(payload):
        return False, "simulated bridge result is not accepted as real execution evidence"
    status = str(payload.get("status", "")).lower()
    if status not in SUCCESS_STATUSES:
        return False, f"status {status!r} is not one of {sorted(SUCCESS_STATUSES)}"
    bridge_id = payload.get("bridge_id")
    if not isinstance(bridge_id, str) or not bridge_id.strip():
        return False, "bridge_id is required for real bridge evidence"
    event_action = _intent_name(event.payload)
    result_action = _intent_name(payload)
    if event_action and result_action and event_action != result_action:
        return False, f"result action {result_action!r} does not match handoff action {event_action!r}"
    if not isinstance(payload.get("timestamp"), str) or not payload["timestamp"].strip():
        return False, "timestamp is required for real bridge evidence"
    evidence = payload.get("execution_evidence")
    if not isinstance(evidence, dict) or not evidence:
        return False, "execution_evidence object is required for real bridge evidence"
    ok, error = validate_execution_evidence(event, evidence)
    if not ok:
        return False, error
    return True, None


def validate_execution_evidence(event: HandoffEvent, evidence: dict[str, Any]) -> tuple[bool, str | None]:
    mode = str(evidence.get("mode", "")).strip().lower()
    if not mode:
        return False, "execution_evidence.mode is required"
    rejected = ("simulated", "simulation", "mock", "dry_run", "dry-run", "test")
    if any(token in mode for token in rejected):
        return False, f"execution_evidence.mode {mode!r} is not accepted as real robot evidence"
    accepted = {"real_robot_api", "physical_robot", "robot_sdk", "robot_ros2", "hardware_api"}
    if mode not in accepted:
        return False, f"execution_evidence.mode {mode!r} is not one of {sorted(accepted)}"
    event_action = _intent_name(event.payload)
    evidence_action = evidence.get("action")
    if event_action and isinstance(evidence_action, str) and evidence_action != event_action:
        return False, f"execution_evidence action {evidence_action!r} does not match handoff action {event_action!r}"
    proof_fields = ("receipt_id", "robot_timestamp", "api_response", "robot_state_after", "hardware_observation")
    if not any(evidence.get(field) for field in proof_fields):
        return False, f"execution_evidence requires one of {', '.join(proof_fields)}"
    return True, None


def _report(
    workspace: Path,
    handoff_log: Path,
    result_log: Path,
    checks: list[RobotBridgeCheck],
    proven_actions: list[str],
) -> RobotBridgeAcceptanceReport:
    status = "fail" if any(check.status == "fail" for check in checks) else "ok"
    return RobotBridgeAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status=status,
        handoff_log=str(handoff_log),
        result_log=str(result_log),
        checks=checks,
        proven_actions=proven_actions,
    )


def render_markdown(report: RobotBridgeAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Robot Bridge Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Handoff log: `{report.handoff_log}`",
        f"- Result log: `{report.result_log}`",
        f"- Proven actions: `{', '.join(report.proven_actions) or 'none'}`",
        "",
        "## Checks",
        "",
        "| Check | Status | Error |",
        "| --- | --- | --- |",
    ]
    for check in report.checks:
        lines.append(f"| `{check.name}` | `{check.status}` | `{check.error or ''}` |")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "robot_bridge_acceptance" / stamp


def write_report(report: RobotBridgeAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate real robot bridge execution evidence for JSONL handoff events.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--handoff-log", default="")
    parser.add_argument("--result-log", default="")
    parser.add_argument("--required-action", action="append", default=[])
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    handoff_log = Path(args.handoff_log).expanduser().resolve() if args.handoff_log else None
    result_log = Path(args.result_log).expanduser().resolve() if args.result_log else None
    required_actions = list(args.required_action) if args.required_action else ["stop"]
    report = build_report(workspace, handoff_log=handoff_log, result_log=result_log, required_actions=required_actions)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Robot bridge acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
