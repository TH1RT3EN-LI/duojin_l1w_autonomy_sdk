import shutil
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.vision_acceptance import build_report, render_markdown


class VisionAcceptanceTest(unittest.TestCase):
    def test_build_report_records_disabled_and_static_contracts(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            config_dir = workspace / "config"
            config_dir.mkdir()
            repo_root = Path(__file__).parents[4]
            source_config_dir = repo_root / "voice_agent_ws" / "config"
            for name in ["audio.json", "model.json", "knowledge.json", "actions.json", "vision.json", "policies.md"]:
                shutil.copyfile(source_config_dir / name, config_dir / name)
            (workspace / "knowledge").mkdir()

            report = build_report(workspace, repo_root, run_dir=workspace / "run")

            self.assertEqual(report.status, "ok")
            step_names = [step.name for step in report.steps]
            self.assertIn("configured_visual_request_contract", step_names)
            self.assertIn("static_file_capture_contract", step_names)
            self.assertIn("runner_logs_visual_status", step_names)
            rendered = render_markdown(report)
            self.assertIn("M260C Voice Agent Vision Acceptance Report", rendered)


if __name__ == "__main__":
    unittest.main()
