import unittest

from m260c_voice_agent.live_acceptance import LiveAcceptanceReport, LiveAcceptanceStep, render_markdown, session_path_from_output


class LiveAcceptanceTest(unittest.TestCase):
    def test_session_path_from_runner_output(self):
        output = "Live run reached max_turns=2; stopping.\nLog: /tmp/voice/20260715/session.jsonl\n"

        self.assertEqual(str(session_path_from_output(output)), "/tmp/voice/20260715/session.jsonl")

    def test_render_markdown_lists_bounded_live_context(self):
        report = LiveAcceptanceReport(
            timestamp="2026-07-15T00:00:00+08:00",
            workspace="/tmp/ws",
            repo_root="/tmp",
            status="fail",
            audio_source="alsa",
            max_turns=2,
            max_seconds=30.0,
            min_turns=2,
            session_path=None,
            steps=[LiveAcceptanceStep("bounded_live_qwen_session", ["python3"], 1, "fail", stderr="no speech")],
        )

        rendered = render_markdown(report)

        self.assertIn("M260C Voice Agent Live Qwen Acceptance Report", rendered)
        self.assertIn("- Audio source: `alsa`", rendered)
        self.assertIn("| `bounded_live_qwen_session` | `fail` | 1 |", rendered)


if __name__ == "__main__":
    unittest.main()
