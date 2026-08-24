from __future__ import annotations

import json
import wave
from dataclasses import asdict, dataclass, field, is_dataclass
from datetime import datetime
from pathlib import Path
from typing import Any


@dataclass
class TurnLog:
    turn_id: int
    timestamp: str
    input_transcript: str = ""
    assistant_text: str = ""
    assistant_spoken_text: str = ""
    assistant_structured_text: str = ""
    audio_file: str | None = None
    image_file: str | None = None
    image_status: str | None = None
    policy_hash: str | None = None
    knowledge_refs: list[dict[str, Any]] = field(default_factory=list)
    tool_call: dict[str, Any] | None = None
    action_confirmed: bool = False
    action_result: dict[str, Any] | None = None
    error: str | None = None


class SessionLogger:
    def __init__(self, logs_root: str | Path):
        self.logs_root = Path(logs_root)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        self.session_dir = self.logs_root / stamp
        self.session_dir.mkdir(parents=True, exist_ok=True)
        self.jsonl_path = self.session_dir / "session.jsonl"
        self._turn_id = 0

    def next_turn_id(self) -> int:
        self._turn_id += 1
        return self._turn_id

    def save_wav(self, name: str, pcm: bytes, sample_rate: int = 16000) -> str:
        safe_name = "".join(ch if ch.isalnum() or ch in "._-" else "_" for ch in name)
        path = self.session_dir / safe_name
        if path.suffix.lower() != ".wav":
            path = path.with_suffix(".wav")
        with wave.open(str(path), "wb") as wav_file:
            wav_file.setnchannels(1)
            wav_file.setsampwidth(2)
            wav_file.setframerate(sample_rate)
            wav_file.writeframes(pcm)
        return str(path)

    def log_turn(self, turn: TurnLog | dict[str, Any]) -> None:
        record = asdict(turn) if is_dataclass(turn) else dict(turn)
        with self.jsonl_path.open("a", encoding="utf-8") as handle:
            handle.write(json.dumps(record, ensure_ascii=False, sort_keys=True) + "\n")

    def make_turn(self, **kwargs: Any) -> TurnLog:
        return TurnLog(
            turn_id=self.next_turn_id(),
            timestamp=datetime.now().astimezone().isoformat(),
            **kwargs,
        )
