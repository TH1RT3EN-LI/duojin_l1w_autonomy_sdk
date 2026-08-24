import json
import subprocess
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from m260c_voice_agent.voice_control_service import (
    GuideSceneRegistry,
    VoiceControlBackend,
    resolve_guide_scene_config,
    with_request_id,
)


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
                    "duration_s": 3,
                    "tags": ["welcome"],
                },
                {
                    "id": "missing_audio",
                    "title": "无音频",
                    "description": "",
                    "text": "这条没有音频文件。",
                    "audio_file": "site_content/guide_audio/missing.wav",
                },
            ]
        },
    )
    return workspace


class VoiceControlServiceTest(unittest.TestCase):
    def test_scene_registry_marks_audio_readiness(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            registry = GuideSceneRegistry.load(workspace)

            scenes = registry.list_public(workspace)

            self.assertTrue(scenes[0]["audio_ready"])
            self.assertFalse(scenes[1]["audio_ready"])

    def test_scene_registry_prefers_site_content_default(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            site_config = workspace / "site_content" / "guide_scenes.json"

            self.assertEqual(resolve_guide_scene_config(workspace), site_config)
            registry = GuideSceneRegistry.load(workspace)
            scenes = registry.list_public(workspace)

            self.assertEqual([scene["id"] for scene in scenes], ["entrance", "missing_audio"])

    def test_scene_registry_falls_back_to_legacy_config_path(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            legacy_config = workspace / "config" / "guide_scenes.json"
            write_json(
                legacy_config,
                {
                    "scenes": [
                        {
                            "id": "legacy_scene",
                            "title": "旧配置景点",
                            "description": "",
                            "text": "旧配置目录中的导览。",
                        }
                    ]
                },
            )

            self.assertEqual(resolve_guide_scene_config(workspace), legacy_config)
            registry = GuideSceneRegistry.load(workspace)
            scenes = registry.list_public(workspace)

            self.assertEqual([scene["id"] for scene in scenes], ["legacy_scene"])

    def test_dry_run_backend_enforces_audio_mode_conflicts(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)

            self.assertEqual(backend.health()["status"], "ok")
            status, body = backend.play_guide("entrance")
            self.assertEqual(status, 200)
            self.assertEqual(body["state"], "guide_playing")
            self.assertTrue(backend.status()["guide_playing"])

            status, body = backend.start_dialogue({"max_turns": 2})
            self.assertEqual(status, 409)
            self.assertEqual(body["error_code"], "guide_playing")
            self.assertEqual(backend.status()["state"], "guide_playing")

            status, body = backend.start_dialogue({"force": True, "max_turns": 2, "max_seconds": 30})
            self.assertEqual(status, 200)
            self.assertEqual(body["state"], "dialogue_active")
            self.assertTrue(backend.status()["dialogue_running"])
            self.assertFalse(backend.status()["guide_playing"])
            self.assertIn("--max-turns", body["command"])

            status, body = backend.play_guide("entrance")
            self.assertEqual(status, 409)
            self.assertEqual(body["error_code"], "dialogue_running")

            status, body = backend.stop_dialogue()
            self.assertEqual(status, 200)
            self.assertTrue(body["stopped"])
            status, body = backend.stop_dialogue()
            self.assertEqual(status, 200)
            self.assertFalse(body["stopped"])
            self.assertEqual(body["state"], "idle")
            self.assertGreaterEqual(len(backend.latest_logs()["events"]), 3)

    def test_unknown_scene_does_not_change_state(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)

            status, body = backend.play_guide("unknown")

            self.assertEqual(status, 404)
            self.assertEqual(body["error_code"], "scene_not_found")
            self.assertEqual(backend.status()["state"], "idle")

    def test_missing_scene_and_invalid_dialogue_options_are_structured_errors(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)

            status, body = backend.play_guide("")
            self.assertEqual(status, 400)
            self.assertEqual(body["error_code"], "missing_scene_id")

            status, body = backend.start_dialogue({"audio_source": "bad"})
            self.assertEqual(status, 400)
            self.assertEqual(body["error_code"], "invalid_dialogue_options")

    def test_toggle_dialogue_and_stop_all(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)

            status, body = backend.toggle_dialogue({"max_turns": 1})
            self.assertEqual(status, 200)
            self.assertEqual(body["action"], "started")
            self.assertEqual(body["state"], "dialogue_active")

            status, body = backend.toggle_dialogue()
            self.assertEqual(status, 200)
            self.assertEqual(body["action"], "stopped")
            self.assertEqual(body["state"], "idle")

            backend.play_guide("entrance")
            status, body = backend.stop_all()
            self.assertEqual(status, 200)
            self.assertTrue(body["guide_stopped"])
            self.assertEqual(body["state"], "idle")

    def test_status_exposes_android_action_hints(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)

            status = backend.status()

            self.assertIn("allowed_actions", status)
            self.assertTrue(status["allowed_actions"]["play_guide"])
            self.assertTrue(status["allowed_actions"]["start_dialogue"])

    def test_non_dry_run_dialogue_uses_log_files_for_process_output(self):
        class FakeProcess:
            pid = 999999
            returncode = None

            def poll(self):
                return None

        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=False)

            with patch("m260c_voice_agent.voice_control_service.subprocess.Popen", return_value=FakeProcess()) as popen:
                status, body = backend.start_dialogue({"max_turns": 1, "max_seconds": 10})

            self.assertEqual(status, 200)
            self.assertEqual(body["state"], "dialogue_active")
            self.assertIn("process_logs", body)
            self.assertTrue(body["process_logs"]["dialogue_stdout"].endswith(".stdout.log"))
            self.assertTrue(body["process_logs"]["dialogue_stderr"].endswith(".stderr.log"))
            self.assertIsNotNone(popen.call_args.kwargs["stdout"])
            self.assertNotEqual(popen.call_args.kwargs["stdout"], subprocess.PIPE)

    def test_response_wrapper_includes_request_id(self):
        payload = with_request_id({"ok": True}, request_id="android-1")

        self.assertTrue(payload["ok"])
        self.assertEqual(payload["request_id"], "android-1")
        self.assertIn("response_timestamp", payload)


if __name__ == "__main__":
    unittest.main()
