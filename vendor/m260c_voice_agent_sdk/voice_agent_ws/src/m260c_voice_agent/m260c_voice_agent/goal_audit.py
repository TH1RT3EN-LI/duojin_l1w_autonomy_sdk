from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any


@dataclass
class GoalGate:
    name: str
    required_for_completion: bool
    status: str
    report_path: str | None = None
    evidence_status: str | None = None
    details: dict[str, Any] = field(default_factory=dict)
    blocking_reason: str | None = None


@dataclass
class GoalAuditReport:
    timestamp: str
    workspace: str
    status: str
    complete: bool
    gates: list[GoalGate]
    summary: dict[str, int]


REPORT_CATEGORIES = {
    "offline_acceptance": "reports/offline_acceptance",
    "control_api_contract_acceptance": "reports/control_api_contract_acceptance",
    "control_service_acceptance": "reports/control_service_acceptance",
    "control_client_acceptance": "reports/control_client_acceptance",
    "guide_playback_acceptance": "reports/guide_playback_acceptance",
    "dialogue_http_acceptance": "reports/dialogue_http_acceptance",
    "handoff_acceptance": "reports/handoff_acceptance",
    "vision_acceptance": "reports/vision_acceptance",
    "hardware_acceptance": "reports/hardware_acceptance",
    "online_acceptance": "reports/online_acceptance",
    "live_acceptance": "reports/live_acceptance",
    "live_session_analysis": "reports/session_analysis",
    "robot_bridge_acceptance": "reports/robot_bridge_acceptance",
    "qwen_image_acceptance": "reports/qwen_image_acceptance",
}


def latest_report_path(workspace: Path, category: str) -> Path | None:
    root = workspace / REPORT_CATEGORIES[category]
    candidates = sorted(root.glob("*/report.json"))
    return candidates[-1] if candidates else None


def latest_online_image_report_path(workspace: Path) -> Path | None:
    root = workspace / REPORT_CATEGORIES["online_acceptance"]
    candidates: list[Path] = []
    for path in sorted(root.glob("*/report.json")):
        try:
            payload = read_report(path)
        except Exception:
            continue
        if _online_image_evidence_ok(payload):
            candidates.append(path)
    return candidates[-1] if candidates else None


def read_report(path: Path) -> dict[str, Any]:
    with path.open(encoding="utf-8") as handle:
        payload = json.load(handle)
    if not isinstance(payload, dict):
        raise ValueError(f"Report is not a JSON object: {path}")
    return payload


def _report_gate(
    workspace: Path,
    *,
    name: str,
    category: str,
    required: bool,
    required_status: str = "ok",
    blocking_reason: str,
) -> GoalGate:
    path = latest_report_path(workspace, category)
    if path is None:
        return GoalGate(
            name=name,
            required_for_completion=required,
            status="missing",
            blocking_reason=blocking_reason if required else None,
        )
    try:
        payload = read_report(path)
        evidence_status = _evidence_status_for_category(category, payload)
    except Exception as exc:
        return GoalGate(
            name=name,
            required_for_completion=required,
            status="fail",
            report_path=str(path),
            blocking_reason=f"Could not read report: {type(exc).__name__}: {exc}",
        )

    status = "ok" if evidence_status == required_status else evidence_status
    return GoalGate(
        name=name,
        required_for_completion=required,
        status=status,
        report_path=str(path),
        evidence_status=evidence_status,
        details=_summary_details(payload),
        blocking_reason=None if status == "ok" else blocking_reason,
    )


def _evidence_status_for_category(category: str, payload: dict[str, Any]) -> str:
    status = str(payload.get("status", "unknown"))
    if category == "hardware_acceptance" and payload.get("stimulus_wav"):
        if payload.get("link_status") == "fail":
            return "fail"
        return "warn"
    return status


def _online_image_evidence_ok(payload: dict[str, Any]) -> bool:
    if payload.get("status") != "ok":
        return False
    if not payload.get("image_input"):
        return False
    session = payload.get("session_report")
    if not isinstance(session, dict):
        return False
    return (
        int(session.get("image_turns", 0) or 0) > 0
        and int(session.get("qwen_event_turns", 0) or 0) > 0
        and int(session.get("error_turns", 0) or 0) == 0
    )


def _qwen_image_gate(workspace: Path) -> GoalGate:
    online_path = latest_online_image_report_path(workspace)
    if online_path is not None:
        try:
            payload = read_report(online_path)
        except Exception as exc:
            return GoalGate(
                name="qwen_realtime_image_input",
                required_for_completion=True,
                status="fail",
                report_path=str(online_path),
                blocking_reason=f"Could not read online image report: {type(exc).__name__}: {exc}",
            )
        return GoalGate(
            name="qwen_realtime_image_input",
            required_for_completion=True,
            status="ok",
            report_path=str(online_path),
            evidence_status=str(payload.get("status", "unknown")),
            details=_summary_details(payload),
        )
    return _report_gate(
        workspace,
        name="qwen_realtime_image_input",
        category="qwen_image_acceptance",
        required=True,
        blocking_reason="Qwen Realtime image input must be verified online with real image understanding, not only offline event construction.",
    )


def _live_qwen_gate(workspace: Path) -> GoalGate:
    live_path = latest_report_path(workspace, "live_acceptance")
    if live_path is not None:
        return _report_gate(
            workspace,
            name="current_live_qwen_session",
            category="live_acceptance",
            required=True,
            blocking_reason="A bounded current live Qwen session acceptance report must be ok.",
        )
    return _report_gate(
        workspace,
        name="current_live_qwen_session",
        category="live_session_analysis",
        required=True,
        blocking_reason="A current live multi-turn Qwen session analysis must be ok.",
    )


def _summary_details(payload: dict[str, Any]) -> dict[str, Any]:
    details: dict[str, Any] = {}
    for key in [
        "timestamp",
        "total_turns",
        "transcript_turns",
        "assistant_turns",
        "qwen_event_turns",
        "error_turns",
        "live_qwen_candidate",
        "session_path",
        "wav_input",
        "image_input",
        "audio_source",
        "max_turns",
        "max_seconds",
        "min_turns",
        "link_status",
        "speech_quality_status",
        "speech_required",
        "stimulus_wav",
        "mode",
        "base_url",
        "control_log",
        "required_scenes",
        "started_at",
        "ended_at",
        "end_event",
        "sent_event_types",
        "handoff_log",
        "result_log",
        "proven_actions",
    ]:
        if key in payload:
            details[key] = payload[key]
    if isinstance(payload.get("steps"), list):
        details["steps"] = [
            {"name": step.get("name"), "status": step.get("status"), "returncode": step.get("returncode")}
            for step in payload["steps"]
            if isinstance(step, dict)
        ]
    if isinstance(payload.get("scene_results"), list):
        details["scene_results"] = [
            {
                "scene_id": result.get("scene_id"),
                "required": result.get("required"),
                "status": result.get("status"),
                "returncode": result.get("returncode"),
                "error": result.get("error"),
            }
            for result in payload["scene_results"]
            if isinstance(result, dict)
        ]
    if isinstance(payload.get("checks"), list):
        details["checks"] = [
            {"name": check.get("name"), "status": check.get("status"), "error": check.get("error")}
            for check in payload["checks"]
            if isinstance(check, dict)
        ]
    if isinstance(payload.get("session_report"), dict):
        session = payload["session_report"]
        details["session_report"] = {
            key: session.get(key)
            for key in ["status", "total_turns", "qwen_event_turns", "error_turns", "live_qwen_candidate"]
            if key in session
        }
    return details


def _manual_missing_gate(name: str, blocking_reason: str) -> GoalGate:
    return GoalGate(
        name=name,
        required_for_completion=True,
        status="missing",
        blocking_reason=blocking_reason,
    )


def build_report(workspace: Path) -> GoalAuditReport:
    workspace = workspace.resolve()
    gates = [
        _report_gate(
            workspace,
            name="offline_framework",
            category="offline_acceptance",
            required=True,
            blocking_reason="Offline acceptance must be ok.",
        ),
        _report_gate(
            workspace,
            name="android_api_contract_spec",
            category="control_api_contract_acceptance",
            required=True,
            blocking_reason="Machine-readable Android HTTP API contract must match the current dry-run backend.",
        ),
        _report_gate(
            workspace,
            name="android_control_service_contract",
            category="control_service_acceptance",
            required=True,
            blocking_reason="Android/WSL voice-control HTTP contract acceptance must be ok.",
        ),
        _report_gate(
            workspace,
            name="android_cli_simulator_contract",
            category="control_client_acceptance",
            required=True,
            blocking_reason="The command-line Android simulator must pass embedded HTTP dry-run acceptance.",
        ),
        _report_gate(
            workspace,
            name="guide_playback_through_http",
            category="guide_playback_acceptance",
            required=True,
            blocking_reason="Every Android guide scene must have non-dry-run HTTP playback evidence with returncode 0.",
        ),
        _report_gate(
            workspace,
            name="dialogue_mode_through_http",
            category="dialogue_http_acceptance",
            required=True,
            blocking_reason="Dialogue mode must be started through the Android HTTP control surface and produce an ok current Qwen session.",
        ),
        _report_gate(
            workspace,
            name="local_handoff_bridge_contract",
            category="handoff_acceptance",
            required=True,
            blocking_reason="Local handoff bridge contract must be ok.",
        ),
        _report_gate(
            workspace,
            name="local_vision_contract",
            category="vision_acceptance",
            required=True,
            blocking_reason="Local vision request/snapshot contract must be ok.",
        ),
        _report_gate(
            workspace,
            name="hardware_capture_playback_probe",
            category="hardware_acceptance",
            required=True,
            blocking_reason="Hardware acceptance must be ok with real ALSA capture/playback and a controlled speech-quality probe or equivalent live-session evidence.",
        ),
        _report_gate(
            workspace,
            name="current_online_qwen_wav",
            category="online_acceptance",
            required=True,
            blocking_reason="Current Qwen WAV acceptance must be ok under real network/API access.",
        ),
        _live_qwen_gate(workspace),
        _report_gate(
            workspace,
            name="real_robot_bridge_execution",
            category="robot_bridge_acceptance",
            required=True,
            blocking_reason="A real robot bridge/API must consume confirmed handoff events and prove physical or API-level execution.",
        ),
        _qwen_image_gate(workspace),
    ]
    summary: dict[str, int] = {
        status: sum(1 for gate in gates if gate.status == status)
        for status in sorted({gate.status for gate in gates})
    }
    summary["required"] = sum(1 for gate in gates if gate.required_for_completion)
    complete = all(gate.status == "ok" for gate in gates if gate.required_for_completion)
    return GoalAuditReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status="ok" if complete else "incomplete",
        complete=complete,
        gates=gates,
        summary=summary,
    )


def render_markdown(report: GoalAuditReport) -> str:
    lines = [
        "# M260C Voice Agent Goal Audit Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Complete: `{str(report.complete).lower()}`",
        "",
        "## Summary",
        "",
        "| Status | Count |",
        "| --- | ---: |",
    ]
    for key in ["ok", "warn", "incomplete", "fail", "missing", "required"]:
        lines.append(f"| `{key}` | {report.summary.get(key, 0)} |")
    lines.extend(
        [
            "",
            "## Gates",
            "",
            "| Gate | Required | Status | Report | Blocking reason |",
            "| --- | --- | --- | --- | --- |",
        ]
    )
    for gate in report.gates:
        lines.append(
            "| "
            f"`{gate.name}` | "
            f"`{str(gate.required_for_completion).lower()}` | "
            f"`{gate.status}` | "
            f"`{gate.report_path or ''}` | "
            f"{gate.blocking_reason or ''} |"
        )
    detail_lines = _gate_detail_lines(report.gates)
    if detail_lines:
        lines.extend(["", "## Gate Details", ""])
        lines.extend(detail_lines)
    lines.append("")
    return "\n".join(lines)


def _gate_detail_lines(gates: list[GoalGate]) -> list[str]:
    lines: list[str] = []
    for gate in gates:
        if not gate.details:
            continue
        details = _compact_gate_details(gate.details)
        if not details:
            continue
        lines.append(f"### `{gate.name}`")
        lines.append("")
        for key, value in details.items():
            lines.append(f"- `{key}`: `{_format_detail_value(value)}`")
        lines.append("")
    if lines and lines[-1] == "":
        lines.pop()
    return lines


def _compact_gate_details(details: dict[str, Any]) -> dict[str, Any]:
    compact: dict[str, Any] = {}
    for key, value in details.items():
        if key == "steps":
            if isinstance(value, list):
                compact["steps"] = ", ".join(
                    f"{step.get('name')}={step.get('status')}"
                    for step in value
                    if isinstance(step, dict) and step.get("name") is not None
                )
            continue
        if key == "checks":
            if isinstance(value, list):
                compact["checks"] = ", ".join(
                    _format_check_summary(check)
                    for check in value
                    if isinstance(check, dict) and check.get("name") is not None
                )
            continue
        if key == "scene_results":
            if isinstance(value, list):
                compact["scene_results"] = ", ".join(
                    _format_scene_result_summary(result)
                    for result in value
                    if isinstance(result, dict) and result.get("scene_id") is not None
                )
            continue
        if key == "session_report":
            if isinstance(value, dict):
                compact["session_report"] = {
                    item_key: item_value
                    for item_key, item_value in value.items()
                    if item_value is not None
                }
            continue
        if value is not None:
            compact[key] = value
    return compact


def _format_check_summary(check: dict[str, Any]) -> str:
    summary = f"{check.get('name')}={check.get('status')}"
    if check.get("error"):
        summary += f" ({check.get('error')})"
    return summary


def _format_scene_result_summary(result: dict[str, Any]) -> str:
    summary = f"{result.get('scene_id')}={result.get('status')}"
    if result.get("returncode") is not None:
        summary += f" (rc={result.get('returncode')})"
    if result.get("error"):
        summary += f" ({result.get('error')})"
    return summary


def _format_detail_value(value: Any) -> str:
    if isinstance(value, bool):
        return str(value).lower()
    if isinstance(value, (dict, list)):
        return json.dumps(value, ensure_ascii=False, sort_keys=True)
    return str(value)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "goal_audit" / stamp


def write_report(report: GoalAuditReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Audit whether the M260C voice-agent goal is complete.")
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
        print(f"Goal audit status: {report.status}")
        print(f"Complete: {str(report.complete).lower()}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
