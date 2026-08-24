from __future__ import annotations

import asyncio
import base64
import json
import uuid
from dataclasses import dataclass, field
from typing import Any

from .audio import chunk_bytes
from .credentials import DashScopeCredentials


MAX_REALTIME_IMAGE_BASE64_BYTES = 256 * 1024


def encode_realtime_jpeg_image(image: bytes) -> str:
    if not image:
        raise ValueError("Qwen Realtime image is empty")
    if not (image.startswith(b"\xff\xd8") and image.endswith(b"\xff\xd9")):
        raise ValueError("Qwen Realtime image must be JPG/JPEG bytes")
    encoded = base64.b64encode(image)
    if len(encoded) > MAX_REALTIME_IMAGE_BASE64_BYTES:
        raise ValueError("Qwen Realtime image is too large after Base64 encoding; maximum is 256 KB")
    return encoded.decode("ascii")


@dataclass(frozen=True)
class RealtimeConfig:
    model: str
    endpoint: str
    voice: str = "Ethan"
    modalities: list[str] = field(default_factory=lambda: ["text", "audio"])
    input_audio_format: str = "pcm"
    output_audio_format: str = "pcm"
    output_sample_rate: int = 24000
    response_timeout_s: float = 60.0
    max_reconnect_attempts: int = 3
    turn_detection: dict[str, Any] = field(default_factory=dict)
    manual_turn_detection: bool = True

    @classmethod
    def from_mapping(cls, mapping: dict[str, Any], credentials: DashScopeCredentials) -> "RealtimeConfig":
        region = credentials.region or mapping.get("region", "cn-beijing")
        model = mapping.get("model", "qwen3.5-omni-flash-realtime")
        if region == "ap-southeast-1":
            if not credentials.workspace_id:
                raise ValueError("DASHSCOPE_WORKSPACE_ID is required for ap-southeast-1 realtime endpoint")
            endpoint = (
                f"wss://{credentials.workspace_id}.ap-southeast-1.maas.aliyuncs.com"
                f"/api-ws/v1/realtime?model={model}"
            )
        else:
            endpoint = f"wss://dashscope.aliyuncs.com/api-ws/v1/realtime?model={model}"
        return cls(
            model=model,
            endpoint=endpoint,
            voice=mapping.get("voice", "Ethan"),
            modalities=list(mapping.get("modalities", ["text", "audio"])),
            input_audio_format=mapping.get("input_audio_format", "pcm"),
            output_audio_format=mapping.get("output_audio_format", "pcm"),
            output_sample_rate=int(mapping.get("output_sample_rate", 24000)),
            response_timeout_s=float(mapping.get("response_timeout_s", 60)),
            max_reconnect_attempts=int(mapping.get("max_reconnect_attempts", 3)),
            turn_detection=dict(mapping.get("turn_detection", {})),
            manual_turn_detection=bool(mapping.get("manual_turn_detection", True)),
        )


@dataclass
class RealtimeResponse:
    input_transcript: str = ""
    assistant_text: str = ""
    assistant_spoken_text: str = ""
    assistant_structured_text: str = ""
    audio_pcm: bytes = b""
    raw_events: list[dict[str, Any]] = field(default_factory=list)
    drained_event_count: int = 0


class QwenRealtimeClient:
    def __init__(self, credentials: DashScopeCredentials, config: RealtimeConfig):
        self.credentials = credentials
        self.config = config
        self.ws: Any = None

    async def connect(self) -> None:
        try:
            import websockets
        except ImportError as exc:
            raise RuntimeError("Missing dependency 'websockets'. Run scripts/install_ubuntu22_ros2.sh.") from exc

        headers = {"Authorization": f"Bearer {self.credentials.api_key}"}
        try:
            self.ws = await websockets.connect(
                self.config.endpoint,
                additional_headers=headers,
                ping_interval=20,
                open_timeout=15,
            )
        except TypeError:
            self.ws = await websockets.connect(
                self.config.endpoint,
                extra_headers=headers,
                ping_interval=20,
                open_timeout=15,
            )

    async def close(self) -> None:
        if self.ws is not None:
            await self.ws.close()
            self.ws = None

    async def reconnect(self, attempts: int | None = None) -> str | None:
        max_attempts = self.config.max_reconnect_attempts if attempts is None else attempts
        max_attempts = max(0, int(max_attempts))
        last_error: str | None = None
        for _attempt in range(max_attempts):
            try:
                await self.close()
            except Exception as exc:
                last_error = f"close_failed={type(exc).__name__}: {exc}"
                self.ws = None
            try:
                await self.connect()
                return None
            except Exception as exc:
                last_error = f"{type(exc).__name__}: {exc}"
                self.ws = None
        return last_error or "reconnect disabled"

    async def send_session_update(self, instructions: str) -> None:
        session = {
            "modalities": self.config.modalities,
            "voice": self.config.voice,
            "input_audio_format": self.config.input_audio_format,
            "output_audio_format": self.config.output_audio_format,
            "instructions": instructions,
        }
        if self.config.manual_turn_detection:
            session["turn_detection"] = None
        else:
            session["turn_detection"] = self.config.turn_detection or None
        await self._send(
            {
                "event_id": self._event_id(),
                "type": "session.update",
                "session": session,
            }
        )

    async def append_image(self, image: bytes) -> None:
        encoded = encode_realtime_jpeg_image(image)
        await self._send(
            {
                "event_id": self._event_id(),
                "type": "input_image_buffer.append",
                "image": encoded,
            }
        )

    async def send_audio_turn(
        self,
        pcm: bytes,
        instructions: str | None = None,
        chunk_size: int = 640,
        images: list[bytes] | None = None,
    ) -> RealtimeResponse:
        if len(pcm) < chunk_size:
            raise ValueError(f"Audio turn is too small for Qwen Realtime commit: {len(pcm)} bytes")
        await self._drain_pending_events(timeout=0.05)
        if instructions:
            await self.send_session_update(instructions)
            await self._drain_session_events()
        for chunk in chunk_bytes(pcm, chunk_size):
            await self._send(
                {
                    "event_id": self._event_id(),
                    "type": "input_audio_buffer.append",
                    "audio": base64.b64encode(chunk).decode("ascii"),
                }
            )
        for image in images or []:
            await self.append_image(image)
        await self._send({"event_id": self._event_id(), "type": "input_audio_buffer.commit"})
        await self._send({"event_id": self._event_id(), "type": "response.create"})
        return await self.receive_response()

    async def _drain_session_events(self) -> None:
        saw_session_update = False
        while True:
            try:
                event = await asyncio.wait_for(self._recv(), timeout=0.2)
            except asyncio.TimeoutError:
                return
            event_type = event.get("type", "")
            if event_type.endswith(".error") or event_type == "error":
                raise RuntimeError(json.dumps(event, ensure_ascii=False))
            if event_type in {"session.updated", "session.created"}:
                saw_session_update = True
                continue
            if saw_session_update:
                return

    async def receive_response(self) -> RealtimeResponse:
        response = RealtimeResponse()
        saw_audio_done = False
        saw_output_item_done = False
        while True:
            event = await asyncio.wait_for(self._recv(), timeout=self.config.response_timeout_s)
            response.raw_events.append(event)
            event_type = self._apply_response_event(response, event)

            if event_type in {"response.done", "response.completed"}:
                response.drained_event_count += await self._drain_pending_events(timeout=0.05)
                return response
            if event_type in {"response.audio.done", "response.output_audio.done"}:
                saw_audio_done = True
            if event_type == "response.output_item.done":
                saw_output_item_done = True
            if saw_audio_done and saw_output_item_done:
                response.drained_event_count += await self._drain_response_tail(response, timeout=0.3)
                return response

    async def _drain_response_tail(self, response: RealtimeResponse, timeout: float) -> int:
        drained = 0
        while True:
            try:
                event = await asyncio.wait_for(self._recv(), timeout=timeout)
            except asyncio.TimeoutError:
                return drained
            response.raw_events.append(event)
            drained += 1
            event_type = self._apply_response_event(response, event)
            if event_type in {"response.done", "response.completed"}:
                drained += await self._drain_pending_events(timeout=0.05)
                return drained

    async def _drain_pending_events(self, timeout: float = 0.05, max_events: int = 100) -> int:
        drained = 0
        for _ in range(max_events):
            try:
                await asyncio.wait_for(self._recv(), timeout=timeout)
            except asyncio.TimeoutError:
                break
            drained += 1
        return drained

    @staticmethod
    def _apply_response_event(response: RealtimeResponse, event: dict[str, Any]) -> str:
        event_type = event.get("type", "")

        if event_type.endswith(".error") or event_type == "error":
            raise RuntimeError(json.dumps(event, ensure_ascii=False))

        if event_type in {
            "conversation.item.input_audio_transcription.completed",
            "input_audio_buffer.transcription.completed",
        }:
            response.input_transcript += event.get("transcript", "")

        if event_type in {
            "response.audio_transcript.delta",
        }:
            delta = event.get("delta") or event.get("text") or event.get("transcript") or ""
            response.assistant_spoken_text += delta
            response.assistant_text += delta

        if event_type in {
            "response.text.delta",
            "response.output_text.delta",
        }:
            delta = event.get("delta") or event.get("text") or event.get("transcript") or ""
            response.assistant_structured_text += delta
            response.assistant_text += delta

        if event_type in {"response.audio.delta", "response.output_audio.delta"}:
            delta = event.get("delta") or event.get("audio") or ""
            if delta:
                response.audio_pcm += base64.b64decode(delta)

        if event_type == "response.output_item.done":
            item = event.get("item", {})
            text, transcript = _extract_text_from_item(item)
            if transcript and transcript not in response.assistant_spoken_text:
                response.assistant_spoken_text += transcript
                if transcript not in response.assistant_text:
                    response.assistant_text += transcript
            if text and text not in response.assistant_structured_text:
                response.assistant_structured_text += text
                if text not in response.assistant_text:
                    response.assistant_text += text
        return event_type

    async def _send(self, event: dict[str, Any]) -> None:
        if self.ws is None:
            raise RuntimeError("Realtime websocket is not connected")
        await self.ws.send(json.dumps(event, ensure_ascii=False))

    async def _recv(self) -> dict[str, Any]:
        if self.ws is None:
            raise RuntimeError("Realtime websocket is not connected")
        message = await self.ws.recv()
        return json.loads(message)

    @staticmethod
    def _event_id() -> str:
        return f"event_{uuid.uuid4().hex}"


def _extract_text_from_item(item: dict[str, Any]) -> tuple[str, str]:
    parts: list[str] = []
    transcripts: list[str] = []
    for content in item.get("content", []) or []:
        if isinstance(content, dict):
            text = content.get("text")
            if text:
                parts.append(text)
            transcript = content.get("transcript")
            if transcript:
                transcripts.append(transcript)
    return "".join(parts), "".join(transcripts)
