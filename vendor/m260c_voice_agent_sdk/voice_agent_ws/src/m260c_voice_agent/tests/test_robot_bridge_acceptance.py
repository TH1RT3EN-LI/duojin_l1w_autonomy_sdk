import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.robot_bridge_acceptance import build_report, render_markdown


def write_jsonl(path: Path, rows):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text("\n".join(json.dumps(row) for row in rows) + "\n", encoding="utf-8")


class RobotBridgeAcceptanceTest(unittest.TestCase):
    def test_real_bridge_result_proves_required_action(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            results = workspace / "results.jsonl"
            write_jsonl(handoff, [{"intent": {"name": "stop", "parameters": {}}, "status": "queued"}])
            write_jsonl(
                results,
                [
                    {
                        "handoff_line": 1,
                        "status": "executed",
                        "bridge_id": "real-dog-bridge-1",
                        "timestamp": "2026-07-15T00:00:00+08:00",
                        "intent": {"name": "stop", "parameters": {}},
                        "execution_evidence": {"mode": "real_robot_api", "action": "stop", "receipt_id": "ack-1"},
                    }
                ],
            )

            report = build_report(workspace, handoff_log=handoff, result_log=results)

            self.assertEqual(report.status, "ok")
            self.assertEqual(report.proven_actions, ["stop"])
            self.assertIn("Robot Bridge Acceptance", render_markdown(report))

    def test_simulated_ack_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            results = workspace / "results.jsonl"
            write_jsonl(handoff, [{"intent": {"name": "stop", "parameters": {}}, "status": "queued"}])
            write_jsonl(
                results,
                [
                    {
                        "handoff_line": 1,
                        "status": "simulated_bridge_ack",
                        "bridge_id": "simulated",
                        "timestamp": "2026-07-15T00:00:00+08:00",
                        "intent": {"name": "stop", "parameters": {}},
                    }
                ],
            )

            report = build_report(workspace, handoff_log=handoff, result_log=results)

            self.assertEqual(report.status, "fail")
            errors = "\n".join(check.error or "" for check in report.checks)
            self.assertIn("simulated bridge result is not accepted", errors)

    def test_missing_result_fails_required_action(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            results = workspace / "results.jsonl"
            write_jsonl(handoff, [{"intent": {"name": "stop", "parameters": {}}, "status": "queued"}])

            report = build_report(workspace, handoff_log=handoff, result_log=results)

            self.assertEqual(report.status, "fail")
            self.assertEqual(report.proven_actions, [])

    def test_zero_return_without_execution_evidence_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            results = workspace / "results.jsonl"
            write_jsonl(handoff, [{"intent": {"name": "stop", "parameters": {}}, "status": "queued"}])
            write_jsonl(
                results,
                [
                    {
                        "handoff_line": 1,
                        "status": "executed",
                        "bridge_id": "real-dog-bridge-1",
                        "timestamp": "2026-07-15T00:00:00+08:00",
                        "intent": {"name": "stop", "parameters": {}},
                    }
                ],
            )

            report = build_report(workspace, handoff_log=handoff, result_log=results)

            self.assertEqual(report.status, "fail")
            errors = "\n".join(check.error or "" for check in report.checks)
            self.assertIn("execution_evidence object is required", errors)

    def test_dry_run_execution_evidence_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            results = workspace / "results.jsonl"
            write_jsonl(handoff, [{"intent": {"name": "stop", "parameters": {}}, "status": "queued"}])
            write_jsonl(
                results,
                [
                    {
                        "handoff_line": 1,
                        "status": "executed",
                        "bridge_id": "real-dog-bridge-1",
                        "timestamp": "2026-07-15T00:00:00+08:00",
                        "intent": {"name": "stop", "parameters": {}},
                        "execution_evidence": {"mode": "dry_run", "action": "stop", "receipt_id": "ack-1"},
                    }
                ],
            )

            report = build_report(workspace, handoff_log=handoff, result_log=results)

            self.assertEqual(report.status, "fail")
            errors = "\n".join(check.error or "" for check in report.checks)
            self.assertIn("not accepted as real robot evidence", errors)


if __name__ == "__main__":
    unittest.main()
