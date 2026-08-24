import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.goal_audit import build_report, latest_online_image_report_path, latest_report_path, render_markdown


def write_report(root: Path, category: str, stamp: str, status: str, **extra):
    path = root / "reports" / category / stamp
    path.mkdir(parents=True)
    payload = {"timestamp": stamp, "status": status}
    payload.update(extra)
    (path / "report.json").write_text(json.dumps(payload), encoding="utf-8")
    return path / "report.json"


class GoalAuditTest(unittest.TestCase):
    def test_latest_report_path_uses_lexicographic_latest_stamp(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            old = write_report(workspace, "offline_acceptance", "20260701_000000", "ok")
            new = write_report(workspace, "offline_acceptance", "20260702_000000", "ok")

            self.assertEqual(latest_report_path(workspace, "offline_acceptance"), new)
            self.assertNotEqual(latest_report_path(workspace, "offline_acceptance"), old)

    def test_build_report_marks_goal_incomplete_when_required_gates_missing_or_failed(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            write_report(workspace, "offline_acceptance", "20260701_000000", "ok")
            write_report(workspace, "handoff_acceptance", "20260701_000000", "ok")
            write_report(workspace, "vision_acceptance", "20260701_000000", "ok")
            write_report(
                workspace,
                "hardware_acceptance",
                "20260701_000000",
                "warn",
                link_status="ok",
                speech_quality_status="unverified",
                speech_required=False,
                steps=[
                    {"name": "hardware_snapshot", "status": "ok", "returncode": 0},
                    {"name": "record_probe", "status": "ok", "returncode": 0},
                    {"name": "analyze_probe", "status": "warn", "returncode": 0},
                ],
            )
            write_report(workspace, "online_acceptance", "20260701_000000", "fail")
            write_report(
                workspace,
                "robot_bridge_acceptance",
                "20260701_000000",
                "fail",
                handoff_log="/tmp/actions.jsonl",
                result_log="/tmp/results.jsonl",
                checks=[
                    {"name": "read_logs", "status": "ok", "error": None},
                    {"name": "bridge_results_present", "status": "fail", "error": "No bridge result rows found."},
                ],
            )
            write_report(
                workspace,
                "qwen_image_acceptance",
                "20260701_000000",
                "warn",
                mode="offline_event_contract_only",
                sent_event_types=["input_audio_buffer.append", "input_image_buffer.append"],
                checks=[{"name": "event_sequence", "status": "ok", "error": None}],
            )

            report = build_report(workspace)
            rendered = render_markdown(report)

            self.assertFalse(report.complete)
            self.assertEqual(report.status, "incomplete")
            gate_statuses = {gate.name: gate.status for gate in report.gates}
            self.assertEqual(gate_statuses["offline_framework"], "ok")
            self.assertEqual(gate_statuses["android_api_contract_spec"], "missing")
            self.assertEqual(gate_statuses["android_control_service_contract"], "missing")
            self.assertEqual(gate_statuses["android_cli_simulator_contract"], "missing")
            self.assertEqual(gate_statuses["guide_playback_through_http"], "missing")
            self.assertEqual(gate_statuses["dialogue_mode_through_http"], "missing")
            self.assertEqual(gate_statuses["hardware_capture_playback_probe"], "warn")
            self.assertEqual(gate_statuses["current_online_qwen_wav"], "fail")
            self.assertEqual(gate_statuses["current_live_qwen_session"], "missing")
            self.assertIn("M260C Voice Agent Goal Audit Report", rendered)
            self.assertIn("real_robot_bridge_execution", rendered)
            self.assertIn("## Gate Details", rendered)
            self.assertIn("### `hardware_capture_playback_probe`", rendered)
            self.assertIn("`link_status`: `ok`", rendered)
            self.assertIn("`speech_quality_status`: `unverified`", rendered)
            self.assertIn("`speech_required`: `false`", rendered)
            self.assertIn("`steps`: `hardware_snapshot=ok, record_probe=ok, analyze_probe=warn`", rendered)
            self.assertIn("`checks`: `read_logs=ok, bridge_results_present=fail (No bridge result rows found.)`", rendered)
            self.assertIn("`mode`: `offline_event_contract_only`", rendered)

    def test_online_image_report_satisfies_qwen_image_gate(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            write_report(workspace, "offline_acceptance", "20260701_000000", "ok")
            write_report(workspace, "control_api_contract_acceptance", "20260701_000000", "ok", contract_id="test-contract")
            write_report(workspace, "control_service_acceptance", "20260701_000000", "ok", mode="backend_dry_run_contract")
            write_report(workspace, "control_client_acceptance", "20260701_000000", "ok", mode="embedded_http_dry_run_client")
            write_report(
                workspace,
                "guide_playback_acceptance",
                "20260701_000000",
                "ok",
                required_scenes=["entrance"],
                scene_results=[{"scene_id": "entrance", "required": True, "status": "ok", "returncode": 0}],
            )
            write_report(
                workspace,
                "dialogue_http_acceptance",
                "20260701_000000",
                "ok",
                started_at="2026-07-01T00:00:00+08:00",
                ended_at="2026-07-01T00:00:30+08:00",
                end_event="dialogue_finished",
                session_path="/tmp/session.jsonl",
                session_report={"status": "ok", "total_turns": 2, "qwen_event_turns": 2, "error_turns": 0, "live_qwen_candidate": True},
            )
            write_report(workspace, "handoff_acceptance", "20260701_000000", "ok")
            write_report(workspace, "vision_acceptance", "20260701_000000", "ok")
            write_report(workspace, "hardware_acceptance", "20260701_000000", "ok")
            write_report(
                workspace,
                "online_acceptance",
                "20260701_000000",
                "ok",
                image_input="/tmp/test.jpg",
                session_report={"image_turns": 1, "qwen_event_turns": 1, "error_turns": 0},
            )
            write_report(workspace, "live_session_analysis", "20260701_000000", "ok")
            write_report(workspace, "robot_bridge_acceptance", "20260701_000000", "ok")
            write_report(workspace, "qwen_image_acceptance", "20260701_000000", "warn", mode="offline_event_contract_only")

            report = build_report(workspace)
            rendered = render_markdown(report)

            self.assertEqual(latest_online_image_report_path(workspace), workspace / "reports" / "online_acceptance" / "20260701_000000" / "report.json")
            gate_statuses = {gate.name: gate.status for gate in report.gates}
            self.assertEqual(gate_statuses["android_api_contract_spec"], "ok")
            self.assertEqual(gate_statuses["android_control_service_contract"], "ok")
            self.assertEqual(gate_statuses["android_cli_simulator_contract"], "ok")
            self.assertEqual(gate_statuses["guide_playback_through_http"], "ok")
            self.assertEqual(gate_statuses["dialogue_mode_through_http"], "ok")
            self.assertEqual(gate_statuses["qwen_realtime_image_input"], "ok")
            self.assertIn("`image_input`: `/tmp/test.jpg`", rendered)

    def test_incomplete_guide_playback_gate_is_counted_and_rendered(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            write_report(
                workspace,
                "guide_playback_acceptance",
                "20260701_000000",
                "incomplete",
                required_scenes=["entrance", "closing"],
                scene_results=[
                    {"scene_id": "entrance", "required": True, "status": "ok", "returncode": 0},
                    {"scene_id": "closing", "required": True, "status": "missing", "error": "No non-dry-run guide_play_started event found."},
                ],
            )

            report = build_report(workspace)
            rendered = render_markdown(report)

            gate_statuses = {gate.name: gate.status for gate in report.gates}
            self.assertEqual(gate_statuses["guide_playback_through_http"], "incomplete")
            self.assertEqual(report.summary["incomplete"], 1)
            self.assertIn("### `guide_playback_through_http`", rendered)
            self.assertIn("entrance=ok (rc=0), closing=missing", rendered)

    def test_stimulus_hardware_failure_is_warn_not_hardware_fail(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            write_report(
                workspace,
                "hardware_acceptance",
                "20260701_000000",
                "fail",
                link_status="ok",
                speech_quality_status="fail",
                stimulus_wav="/tmp/stimulus.wav",
            )

            report = build_report(workspace)
            rendered = render_markdown(report)

            gate_statuses = {gate.name: gate.status for gate in report.gates}
            self.assertEqual(gate_statuses["hardware_capture_playback_probe"], "warn")
            self.assertIn("`stimulus_wav`: `/tmp/stimulus.wav`", rendered)


if __name__ == "__main__":
    unittest.main()
