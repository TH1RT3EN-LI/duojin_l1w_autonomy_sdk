import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.control_api_contract_acceptance import build_report, render_markdown, write_report
from m260c_voice_agent.voice_control_service import SERVICE_VERSION


def write_json(path: Path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")


def make_workspace(tmpdir: str) -> Path:
    workspace = Path(tmpdir) / "voice_agent_ws"
    config = workspace / "config"
    write_json(config / "model.json", {})
    write_json(config / "audio.json", {"playback": {"method": "alsa", "alsa_device": "default"}})
    write_json(config / "actions.json", {"actions": {"stop": {"direct": True, "parameters": {}}}})
    write_json(config / "knowledge.json", {})
    write_json(config / "vision.json", {})
    write_json(
        workspace / "site_content" / "guide_scenes.json",
        {
            "scenes": [
                {
                    "id": "entrance",
                    "title": "入口导览",
                    "description": "欢迎",
                    "text": "欢迎。",
                    "audio_file": "site_content/guide_audio/entrance.wav",
                    "duration_s": 3,
                    "tags": ["welcome"],
                }
            ]
        },
    )
    return workspace


def contract_payload(api_version=SERVICE_VERSION):
    return {
        "contract_id": "test-contract",
        "service": "m260c_voice_control_service",
        "api_version": api_version,
        "response_envelope": {
            "required_fields": ["ok", "request_id", "response_timestamp"],
            "error_required_fields": ["ok", "request_id", "response_timestamp", "error_code", "error"],
        },
        "endpoints": [
            {"method": "GET", "path": "/health", "required_response_fields": ["ok", "service", "version", "status", "state", "timestamp", "workspace", "dry_run", "guide_scene_count"]},
            {"method": "GET", "path": "/voice/status", "required_response_fields": ["ok", "state", "mode", "busy", "active_job", "active_scene_id", "dialogue_running", "guide_playing", "allowed_actions", "last_error", "error_code", "last_session_path", "control_log", "timestamp"], "required_allowed_actions": ["play_guide", "stop_guide", "start_dialogue", "stop_dialogue", "force_takeover"]},
            {"method": "GET", "path": "/guide/scenes", "required_response_fields": ["ok", "count", "scenes"], "required_scene_fields": ["id", "title", "description", "text", "audio_file", "duration_s", "tags", "audio_ready"]},
            {"method": "GET", "path": "/logs/latest", "required_response_fields": ["ok", "control_log", "events", "latest_session_path"]},
            {"method": "POST", "path": "/guide/play", "request_fields": ["scene_id", "force"], "required_success_fields": ["ok", "state", "mode", "scene"], "error_codes": ["missing_scene_id", "scene_not_found"]},
            {"method": "POST", "path": "/guide/stop", "request_fields": [], "required_success_fields": ["ok", "stopped", "state", "mode"]},
            {"method": "POST", "path": "/voice/dialogue/start", "request_fields": ["force", "audio_source", "max_turns", "max_seconds", "actions_config"], "required_success_fields": ["ok", "state", "mode", "command"], "error_codes": ["invalid_dialogue_options"]},
            {"method": "POST", "path": "/voice/dialogue/stop", "request_fields": [], "required_success_fields": ["ok", "stopped", "state", "mode"]},
            {"method": "POST", "path": "/voice/dialogue/toggle", "request_fields": ["force", "audio_source", "max_turns", "max_seconds", "actions_config"], "required_success_fields": ["ok", "state", "mode", "action"]},
            {"method": "POST", "path": "/voice/stop", "request_fields": [], "required_success_fields": ["ok", "stopped", "guide_stopped", "dialogue_stopped", "state", "mode"]},
        ],
        "stable_error_codes": [
            "not_found",
            "missing_scene_id",
            "scene_not_found",
            "invalid_dialogue_options",
        ],
    }


class ControlApiContractAcceptanceTest(unittest.TestCase):
    def test_contract_acceptance_report_ok_and_writable(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            contract = Path(tmpdir) / "contract.json"
            write_json(contract, contract_payload())

            report = build_report(workspace, Path(tmpdir), contract_path=contract)
            rendered = render_markdown(report)
            json_path, md_path = write_report(report, workspace / "reports" / "control_api_contract_acceptance" / "test")

            self.assertEqual(report.status, "ok")
            self.assertIn("M260C Voice Control API Contract Acceptance Report", rendered)
            self.assertTrue(json_path.exists())
            self.assertTrue(md_path.exists())

    def test_version_mismatch_fails_metadata_step(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            contract = Path(tmpdir) / "contract.json"
            write_json(contract, contract_payload(api_version="0.0.0"))

            report = build_report(workspace, Path(tmpdir), contract_path=contract)

            self.assertEqual(report.status, "fail")
            steps = {step.name: step for step in report.steps}
            self.assertEqual(steps["contract_metadata"].status, "fail")


if __name__ == "__main__":
    unittest.main()
