import unittest
from pathlib import Path

from m260c_voice_agent.online_acceptance import (
    OnlineAcceptanceReport,
    OnlineAcceptanceStep,
    render_markdown,
    session_path_from_output,
)


class OnlineAcceptanceTest(unittest.TestCase):
    def test_session_path_from_runner_output(self):
        output = "Transcript: 你好\nAssistant: 你好\nLog: /tmp/voice/20260715/session.jsonl\n"

        self.assertEqual(session_path_from_output(output), Path("/tmp/voice/20260715/session.jsonl"))

    def test_render_markdown_lists_status_and_steps(self):
        report = OnlineAcceptanceReport(
            timestamp="2026-07-15T00:00:00+08:00",
            workspace="/tmp/ws",
            repo_root="/tmp",
            status="fail",
            wav_input="/tmp/in.wav",
            image_input="/tmp/in.jpg",
            session_path=None,
            steps=[OnlineAcceptanceStep("qwen_wav_replay", ["python3"], 1, "fail", stderr="network failed")],
        )

        rendered = render_markdown(report)

        self.assertIn("M260C Voice Agent Online Qwen Acceptance Report", rendered)
        self.assertIn("| `qwen_wav_replay` | `fail` | 1 |", rendered)
        self.assertIn("`/tmp/in.wav`", rendered)
        self.assertIn("`/tmp/in.jpg`", rendered)


if __name__ == "__main__":
    unittest.main()
