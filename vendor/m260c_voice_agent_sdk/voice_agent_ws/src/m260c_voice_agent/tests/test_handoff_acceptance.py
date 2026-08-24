import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.action_handoff import read_cursor, read_handoff_events
from m260c_voice_agent.handoff_acceptance import build_report, render_markdown


class HandoffAcceptanceTest(unittest.TestCase):
    def test_build_report_exercises_direct_confirmed_and_ack_flow(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            config_dir = workspace / "config"
            config_dir.mkdir()
            source_config = Path(__file__).parents[3] / "config" / "actions.json"
            (config_dir / "actions.json").write_text(source_config.read_text(encoding="utf-8"), encoding="utf-8")
            for name in ["audio.json", "model.json", "knowledge.json", "vision.json"]:
                (config_dir / name).write_text("{}", encoding="utf-8")

            report = build_report(workspace, run_dir=workspace / "run")

            self.assertEqual(report.status, "ok")
            events = read_handoff_events(report.artifacts["handoff_log"])
            self.assertEqual([event.payload["intent"]["name"] for event in events], ["stop", "move_forward"])
            self.assertEqual(read_cursor(report.artifacts["cursor"]), 2)
            rendered = render_markdown(report)
            self.assertIn("M260C Voice Agent Handoff Acceptance Report", rendered)
            self.assertIn("bridge_consumes_and_acks", rendered)


if __name__ == "__main__":
    unittest.main()
