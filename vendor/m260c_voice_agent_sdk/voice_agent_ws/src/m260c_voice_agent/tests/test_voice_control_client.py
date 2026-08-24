import argparse
import json
import unittest

from m260c_voice_agent.voice_control_client import VoiceControlHttpClient, execute_command, render_status_bar


class FakeResponse:
    def __init__(self, status, payload):
        self._status = status
        self._payload = payload

    def __enter__(self):
        return self

    def __exit__(self, exc_type, exc, tb):
        return False

    def getcode(self):
        return self._status

    def read(self):
        return json.dumps(self._payload).encode("utf-8")


class FakeOpener:
    def __init__(self):
        self.calls = []

    def __call__(self, req, timeout):
        payload = json.loads(req.data.decode("utf-8")) if req.data else None
        self.calls.append(
            {
                "method": req.get_method(),
                "url": req.full_url,
                "payload": payload,
                "headers": dict(req.header_items()),
                "timeout": timeout,
            }
        )
        return FakeResponse(200, {"ok": True, "state": "idle", "request_id": req.headers.get("X-request-id")})


def make_args(**overrides):
    defaults = {
        "command": "status",
        "scene_id": "",
        "force": False,
        "audio_source": "alsa",
        "max_turns": 0,
        "max_seconds": 0.0,
        "actions_config": "",
        "log_limit": 20,
    }
    defaults.update(overrides)
    return argparse.Namespace(**defaults)


class VoiceControlClientTest(unittest.TestCase):
    def test_play_command_sends_android_http_shape(self):
        opener = FakeOpener()
        client = VoiceControlHttpClient("http://robot.local:8765", opener=opener, timeout_s=3)

        result = execute_command(client, make_args(command="play", scene_id="entrance", force=True))

        self.assertTrue(result.ok)
        self.assertEqual(opener.calls[0]["method"], "POST")
        self.assertEqual(opener.calls[0]["url"], "http://robot.local:8765/guide/play")
        self.assertEqual(opener.calls[0]["payload"], {"scene_id": "entrance", "force": True})
        self.assertIn("X-request-id", opener.calls[0]["headers"])
        self.assertEqual(opener.calls[0]["timeout"], 3)

    def test_toggle_dialogue_command_sends_bounded_options(self):
        opener = FakeOpener()
        client = VoiceControlHttpClient("http://127.0.0.1:8765/", opener=opener)

        execute_command(client, make_args(command="toggle-dialogue", force=True, max_turns=2, max_seconds=60))

        self.assertEqual(opener.calls[0]["method"], "POST")
        self.assertEqual(opener.calls[0]["url"], "http://127.0.0.1:8765/voice/dialogue/toggle")
        self.assertEqual(
            opener.calls[0]["payload"],
            {"force": True, "audio_source": "alsa", "max_turns": 2, "max_seconds": 60.0},
        )

    def test_missing_scene_id_is_local_error(self):
        opener = FakeOpener()
        client = VoiceControlHttpClient("http://127.0.0.1:8765", opener=opener)

        result = execute_command(client, make_args(command="play"))

        self.assertFalse(result.ok)
        self.assertEqual(result.body["error_code"], "missing_scene_id")
        self.assertEqual(opener.calls, [])

    def test_status_bar_renders_connection_and_state(self):
        self.assertIn("对话: 开启", render_status_bar({"ok": True, "state": "dialogue_active", "dialogue_running": True}))
        self.assertIn("连接异常", render_status_bar({"ok": False, "error_code": "connection_failed"}))


if __name__ == "__main__":
    unittest.main()
