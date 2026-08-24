import json
import sys
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.action_bridge import (
    CommandBridgeConfig,
    load_command_bridge_config,
    parse_execution_evidence,
    run_command_bridge,
)
from m260c_voice_agent.robot_bridge_acceptance import build_report as build_robot_bridge_report


class ActionBridgeTest(unittest.TestCase):
    def test_load_command_bridge_config_rejects_shell_string(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = Path(tmpdir) / "bridge.json"
            path.write_text(
                json.dumps(
                    {
                        "bridge_id": "test-bridge",
                        "commands": {"stop": "echo unsafe"},
                    }
                ),
                encoding="utf-8",
            )

            with self.assertRaises(ValueError):
                load_command_bridge_config(path)

    def test_command_bridge_consumes_event_and_writes_real_result(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            cursor = workspace / "cursor.txt"
            results = workspace / "results.jsonl"
            handoff.write_text(
                json.dumps({"intent": {"name": "stop", "parameters": {}}, "status": "queued"}) + "\n",
                encoding="utf-8",
            )
            config = CommandBridgeConfig(
                bridge_id="test-command-bridge",
                commands={
                    "stop": [
                        sys.executable,
                        "-c",
                        (
                            "import json,sys;"
                            "event=json.load(sys.stdin);"
                            "print(json.dumps({'mode':'real_robot_api','action':event['intent']['name'],"
                            "'receipt_id':'ack-1'}))"
                        ),
                    ]
                },
            )

            summary = run_command_bridge(
                handoff_log=handoff,
                cursor_path=cursor,
                result_log=results,
                config=config,
                limit=1,
                cwd=workspace,
            )

            self.assertEqual(summary.processed, 1)
            self.assertEqual(summary.succeeded, 1)
            self.assertEqual(summary.failed, 0)
            self.assertEqual(cursor.read_text(encoding="utf-8").strip(), "1")
            row = json.loads(results.read_text(encoding="utf-8").splitlines()[0])
            self.assertEqual(row["status"], "executed")
            self.assertEqual(row["bridge_id"], "test-command-bridge")
            self.assertEqual(row["handoff_line"], 1)
            self.assertEqual(row["intent"]["name"], "stop")
            self.assertEqual(row["execution_evidence"]["mode"], "real_robot_api")

            bridge_report = build_robot_bridge_report(workspace, handoff_log=handoff, result_log=results)
            self.assertEqual(bridge_report.status, "ok")
            self.assertEqual(bridge_report.proven_actions, ["stop"])

    def test_command_bridge_requires_execution_evidence_by_default(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            cursor = workspace / "cursor.txt"
            results = workspace / "results.jsonl"
            handoff.write_text(
                json.dumps({"intent": {"name": "stop", "parameters": {}}, "status": "queued"}) + "\n",
                encoding="utf-8",
            )
            config = CommandBridgeConfig(
                bridge_id="test-command-bridge",
                commands={"stop": [sys.executable, "-c", "import json,sys; json.load(sys.stdin)"]},
            )

            summary = run_command_bridge(
                handoff_log=handoff,
                cursor_path=cursor,
                result_log=results,
                config=config,
                limit=1,
                cwd=workspace,
            )

            self.assertEqual(summary.succeeded, 0)
            self.assertEqual(summary.failed, 1)
            row = json.loads(results.read_text(encoding="utf-8").splitlines()[0])
            self.assertIn("execution evidence", row["error"])

    def test_command_bridge_records_failed_missing_action(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            handoff = workspace / "actions.jsonl"
            cursor = workspace / "cursor.txt"
            results = workspace / "results.jsonl"
            handoff.write_text(
                json.dumps({"intent": {"name": "sit", "parameters": {}}, "status": "queued"}) + "\n",
                encoding="utf-8",
            )
            config = CommandBridgeConfig(bridge_id="test-command-bridge", commands={"stop": [sys.executable, "-c", "pass"]})

            summary = run_command_bridge(
                handoff_log=handoff,
                cursor_path=cursor,
                result_log=results,
                config=config,
                limit=1,
                cwd=workspace,
            )

            self.assertEqual(summary.succeeded, 0)
            self.assertEqual(summary.failed, 1)
            row = json.loads(results.read_text(encoding="utf-8").splitlines()[0])
            self.assertEqual(row["status"], "failed")
            self.assertIn("no command configured", row["error"])

    def test_parse_execution_evidence_uses_last_json_stdout_line(self):
        evidence = parse_execution_evidence('log line\n{"mode":"robot_sdk","receipt_id":"42"}\n')

        self.assertEqual(evidence["mode"], "robot_sdk")


if __name__ == "__main__":
    unittest.main()
