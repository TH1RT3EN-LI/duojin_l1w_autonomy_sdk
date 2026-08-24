import asyncio
import json
import unittest

from m260c_voice_agent.credentials import DashScopeCredentials
from m260c_voice_agent.qwen_realtime import QwenRealtimeClient, RealtimeConfig


class FakeWebSocket:
    def __init__(self, events=None):
        self.events = list(events or [])
        self.sent = []

    async def send(self, message):
        self.sent.append(json.loads(message))

    async def recv(self):
        if not self.events:
            await asyncio.sleep(1)
            raise AssertionError("unexpected recv")
        return json.dumps(self.events.pop(0))

    async def close(self):
        pass


class ReconnectClient(QwenRealtimeClient):
    def __init__(self, failures_before_success):
        super().__init__(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid", max_reconnect_attempts=3),
        )
        self.failures_before_success = failures_before_success
        self.connect_calls = 0
        self.close_calls = 0

    async def connect(self):
        self.connect_calls += 1
        if self.connect_calls <= self.failures_before_success:
            raise RuntimeError(f"connect failed {self.connect_calls}")
        self.ws = FakeWebSocket()

    async def close(self):
        self.close_calls += 1
        self.ws = None


class QwenRealtimeTest(unittest.IsolatedAsyncioTestCase):
    async def test_config_reads_max_reconnect_attempts(self):
        config = RealtimeConfig.from_mapping(
            {"model": "test", "max_reconnect_attempts": 5},
            DashScopeCredentials(api_key="test"),
        )

        self.assertEqual(config.max_reconnect_attempts, 5)

    async def test_manual_session_update_disables_server_turn_detection(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid", manual_turn_detection=True),
        )
        ws = FakeWebSocket()
        client.ws = ws

        await client.send_session_update("test instructions")

        self.assertEqual(ws.sent[0]["type"], "session.update")
        self.assertIsNone(ws.sent[0]["session"]["turn_detection"])

    async def test_receive_response_waits_for_output_item_tail(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid", response_timeout_s=1),
        )
        ws = FakeWebSocket(
            [
                {"type": "response.audio_transcript.delta", "delta": "Bonjour"},
                {"type": "response.audio.done"},
                {"type": "response.output_item.done", "item": {"content": [{"text": "Bonjour"}]}},
                {"type": "response.done"},
            ]
        )
        client.ws = ws

        response = await client.receive_response()

        self.assertEqual(response.assistant_text, "Bonjour")
        self.assertEqual(response.assistant_spoken_text, "Bonjour")
        self.assertEqual(response.assistant_structured_text, "Bonjour")
        self.assertEqual([event["type"] for event in response.raw_events], [
            "response.audio_transcript.delta",
            "response.audio.done",
            "response.output_item.done",
            "response.done",
        ])
        self.assertEqual(ws.events, [])

    async def test_send_audio_turn_can_append_image_before_commit(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid", response_timeout_s=1),
        )
        ws = FakeWebSocket(
            [
                {"type": "response.text.delta", "delta": "ok"},
                {"type": "response.done"},
            ]
        )
        client.ws = ws
        async def no_pending_events(*_args, **_kwargs):
            return 0
        client._drain_pending_events = no_pending_events

        response = await client.send_audio_turn(b"\x00" * 640, images=[b"\xff\xd8test\xff\xd9"])

        self.assertEqual(response.assistant_text, "ok")
        self.assertEqual(response.assistant_spoken_text, "")
        self.assertEqual(response.assistant_structured_text, "ok")
        sent_types = [event["type"] for event in ws.sent]
        self.assertEqual(
            sent_types,
            [
                "input_audio_buffer.append",
                "input_image_buffer.append",
                "input_audio_buffer.commit",
                "response.create",
            ],
        )
        self.assertIn("image", ws.sent[1])

    async def test_receive_response_separates_spoken_and_structured_text(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid", response_timeout_s=1),
        )
        ws = FakeWebSocket(
            [
                {"type": "response.audio_transcript.delta", "delta": "收到，准备左转。"},
                {"type": "response.output_text.delta", "delta": '<action_intent>{"name":"turn_left"}</action_intent>'},
                {"type": "response.done"},
            ]
        )
        client.ws = ws

        response = await client.receive_response()

        self.assertEqual(response.assistant_spoken_text, "收到，准备左转。")
        self.assertEqual(response.assistant_structured_text, '<action_intent>{"name":"turn_left"}</action_intent>')
        self.assertIn("收到，准备左转。", response.assistant_text)
        self.assertIn("turn_left", response.assistant_text)

    async def test_append_image_rejects_non_jpeg_payload(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid"),
        )
        client.ws = FakeWebSocket()

        with self.assertRaises(ValueError):
            await client.append_image(b"not a jpeg")

    async def test_append_image_rejects_oversized_base64_payload(self):
        client = QwenRealtimeClient(
            DashScopeCredentials(api_key="test"),
            RealtimeConfig(model="test", endpoint="wss://example.invalid"),
        )
        client.ws = FakeWebSocket()

        with self.assertRaises(ValueError):
            await client.append_image(b"\xff\xd8" + (b"x" * (256 * 1024)) + b"\xff\xd9")

    async def test_reconnect_retries_until_success(self):
        client = ReconnectClient(failures_before_success=2)

        error = await client.reconnect()

        self.assertIsNone(error)
        self.assertEqual(client.connect_calls, 3)
        self.assertEqual(client.close_calls, 3)
        self.assertIsNotNone(client.ws)

    async def test_reconnect_reports_last_error_after_exhaustion(self):
        client = ReconnectClient(failures_before_success=10)

        error = await client.reconnect(attempts=2)

        self.assertIn("RuntimeError", error)
        self.assertIn("connect failed 2", error)
        self.assertEqual(client.connect_calls, 2)
        self.assertIsNone(client.ws)


if __name__ == "__main__":
    unittest.main()
