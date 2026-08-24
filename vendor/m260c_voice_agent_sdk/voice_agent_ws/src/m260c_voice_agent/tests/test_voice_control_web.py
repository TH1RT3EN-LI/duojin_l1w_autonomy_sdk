import json
import tempfile
import threading
import unittest
from pathlib import Path
from urllib import request

from m260c_voice_agent.voice_control_service import VoiceControlBackend
from m260c_voice_agent.voice_control_web import create_web_server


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
    audio = workspace / "guide_audio" / "entrance.wav"
    audio.parent.mkdir(parents=True, exist_ok=True)
    audio.write_bytes(b"not-a-real-wav")
    write_json(
        config / "guide_scenes.json",
        {
            "scenes": [
                {
                    "id": "entrance",
                    "title": "入口导览",
                    "description": "欢迎",
                    "text": "欢迎来到导览。",
                    "audio_file": "guide_audio/entrance.wav",
                }
            ]
        },
    )
    return workspace


def http_get(base_url: str, path: str):
    with request.urlopen(base_url + path, timeout=5) as response:
        return response.status, response.headers.get("Content-Type", ""), response.read()


def http_post_json(base_url: str, path: str, payload: dict):
    body = json.dumps(payload).encode("utf-8")
    req = request.Request(
        base_url + path,
        data=body,
        headers={"Content-Type": "application/json; charset=utf-8"},
        method="POST",
    )
    with request.urlopen(req, timeout=5) as response:
        return response.status, json.loads(response.read().decode("utf-8"))


class VoiceControlWebTest(unittest.TestCase):
    def test_web_static_assets_and_control_api_share_one_port(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            backend = VoiceControlBackend(workspace, workspace.parent, dry_run=True)
            server = create_web_server(backend, "127.0.0.1", 0)
            host, port = server.server_address
            thread = threading.Thread(target=server.serve_forever, daemon=True)
            thread.start()
            base_url = f"http://{host}:{port}"
            try:
                status, content_type, body = http_get(base_url, "/")
                self.assertEqual(status, 200)
                self.assertIn("text/html", content_type)
                self.assertIn(b"M260C Voice Remote", body)

                status, content_type, body = http_get(base_url, "/app.js")
                self.assertEqual(status, 200)
                self.assertIn("application/javascript", content_type)
                self.assertIn(b"STATUS_POLL_INTERVAL_MS", body)

                status, content_type, body = http_get(base_url, "/app.css")
                self.assertEqual(status, 200)
                self.assertIn("text/css", content_type)
                self.assertIn(b"scene-button", body)

                status, content_type, body = http_get(base_url, "/health")
                self.assertEqual(status, 200)
                self.assertIn("application/json", content_type)
                self.assertTrue(json.loads(body.decode("utf-8"))["ok"])

                status, body = http_post_json(base_url, "/guide/play", {"scene_id": "entrance"})
                self.assertEqual(status, 200)
                self.assertEqual(body["state"], "guide_playing")
                self.assertTrue(backend.status()["guide_playing"])
            finally:
                server.shutdown()
                server.server_close()
                thread.join(timeout=2)


if __name__ == "__main__":
    unittest.main()
