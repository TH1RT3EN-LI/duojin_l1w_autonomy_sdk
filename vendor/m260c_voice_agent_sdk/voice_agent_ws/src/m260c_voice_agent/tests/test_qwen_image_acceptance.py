import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.qwen_image_acceptance import build_report, render_markdown


class QwenImageAcceptanceTest(unittest.TestCase):
    def test_build_report_warns_for_offline_only_but_validates_event_contract(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            report = build_report(Path(tmpdir))

        self.assertEqual(report.status, "warn")
        self.assertEqual(
            report.sent_event_types,
            ["input_audio_buffer.append", "input_image_buffer.append", "input_audio_buffer.commit", "response.create"],
        )
        self.assertIn("offline_event_contract_only", render_markdown(report))


if __name__ == "__main__":
    unittest.main()
