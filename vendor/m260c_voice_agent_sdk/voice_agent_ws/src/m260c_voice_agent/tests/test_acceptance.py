import unittest

from m260c_voice_agent.acceptance import AcceptanceReport, AcceptanceStep, render_markdown


class AcceptanceReportTest(unittest.TestCase):
    def test_render_markdown_lists_steps_and_artifacts(self):
        report = AcceptanceReport(
            timestamp="2026-07-15T00:00:00+08:00",
            workspace="/tmp/ws",
            repo_root="/tmp",
            status="ok",
            steps=[
                AcceptanceStep("unit_tests", ["python3"], 0, "ok"),
                AcceptanceStep("doctor", ["doctor"], 0, "ok"),
            ],
            artifacts={"wav_replay_input": "/tmp/sample.wav"},
        )

        rendered = render_markdown(report)

        self.assertIn("M260C Voice Agent Offline Acceptance Report", rendered)
        self.assertIn("| `unit_tests` | `ok` | 0 |", rendered)
        self.assertIn("`wav_replay_input`", rendered)
        self.assertIn("/tmp/sample.wav", rendered)


if __name__ == "__main__":
    unittest.main()
