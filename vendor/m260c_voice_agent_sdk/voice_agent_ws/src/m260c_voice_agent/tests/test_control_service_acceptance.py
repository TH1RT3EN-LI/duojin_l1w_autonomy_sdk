import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.control_service_acceptance import build_backend_report, render_markdown, write_report


def write_json(path: Path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")


def make_workspace(tmpdir: str) -> Path:
    workspace = Path(tmpdir)
    config = workspace / "config"
    write_json(config / "model.json", {})
    write_json(config / "audio.json", {"playback": {"method": "alsa", "alsa_device": "default"}})
    write_json(config / "actions.json", {"actions": {"stop": {"direct": True, "parameters": {}}}})
    write_json(config / "knowledge.json", {})
    write_json(config / "vision.json", {})
    audio = workspace / "site_content" / "guide_audio" / "entrance.wav"
    audio.parent.mkdir(parents=True, exist_ok=True)
    audio.write_bytes(b"not-a-real-wav")
    write_json(
        workspace / "site_content" / "guide_scenes.json",
        {
            "scenes": [
                {
                    "id": "entrance",
                    "title": "入口导览",
                    "description": "欢迎",
                    "text": "欢迎来到导览。",
                    "audio_file": "site_content/guide_audio/entrance.wav",
                }
            ]
        },
    )
    return workspace


class ControlServiceAcceptanceTest(unittest.TestCase):
    def test_backend_acceptance_report_is_ok_and_writable(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)

            report = build_backend_report(workspace, workspace.parent)
            rendered = render_markdown(report)
            json_path, md_path = write_report(report, workspace / "reports" / "control_service_acceptance" / "test")

            self.assertEqual(report.status, "ok")
            self.assertEqual(report.mode, "backend_dry_run_contract")
            self.assertTrue(json_path.exists())
            self.assertTrue(md_path.exists())
            self.assertIn("M260C Voice Control Service Acceptance Report", rendered)
            step_statuses = {step.name: step.status for step in report.steps}
            self.assertEqual(step_statuses["guide_dialogue_mutex_and_force"], "ok")
            self.assertEqual(step_statuses["error_and_request_id_contract"], "ok")


if __name__ == "__main__":
    unittest.main()
