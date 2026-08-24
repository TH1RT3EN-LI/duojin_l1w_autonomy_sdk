import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.control_client_acceptance import ControlClientAcceptanceReport, ControlClientStep, render_markdown, write_report


class ControlClientAcceptanceTest(unittest.TestCase):
    def test_render_markdown_and_write_report(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            report = ControlClientAcceptanceReport(
                timestamp="2026-08-01T00:00:00+08:00",
                workspace=tmpdir,
                repo_root=str(Path(tmpdir).parent),
                status="ok",
                mode="embedded_http_dry_run_client",
                base_url="http://127.0.0.1:12345",
                steps=[ControlClientStep("client_status_bar_rendering", "ok", {"rendered": "状态: idle"})],
                artifacts={"control_log": str(Path(tmpdir) / "events.jsonl")},
            )

            rendered = render_markdown(report)
            json_path, md_path = write_report(report, Path(tmpdir) / "reports" / "control_client_acceptance" / "test")

            self.assertIn("M260C Voice Control Client Acceptance Report", rendered)
            self.assertIn("client_status_bar_rendering", rendered)
            self.assertTrue(json_path.exists())
            self.assertTrue(md_path.exists())


if __name__ == "__main__":
    unittest.main()
