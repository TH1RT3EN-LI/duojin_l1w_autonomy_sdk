from __future__ import annotations

from collections import deque
from dataclasses import dataclass

from .audio import pcm16_rms


@dataclass(frozen=True)
class VadConfig:
    sample_rate: int = 16000
    frame_ms: int = 20
    energy_threshold: int = 500
    speech_start_ms: int = 20
    pre_roll_ms: int = 500
    silence_end_ms: int = 800
    max_utterance_ms: int = 15000

    @property
    def pre_roll_frames(self) -> int:
        return max(0, self.pre_roll_ms // self.frame_ms)

    @property
    def speech_start_frames(self) -> int:
        return max(1, self.speech_start_ms // self.frame_ms)

    @property
    def silence_end_frames(self) -> int:
        return max(1, self.silence_end_ms // self.frame_ms)

    @property
    def max_utterance_frames(self) -> int:
        return max(1, self.max_utterance_ms // self.frame_ms)


@dataclass(frozen=True)
class SpeechTurn:
    pcm: bytes
    reason: str
    frame_count: int
    peak_rms: int

    @property
    def duration_s(self) -> float:
        return self.frame_count * 0.02


class EnergyVadSegmenter:
    def __init__(self, config: VadConfig | None = None):
        self.config = config or VadConfig()
        self._pre_roll: deque[bytes] = deque(maxlen=self.config.pre_roll_frames)
        self._candidate_frames: list[bytes] = []
        self._speech_frames: list[bytes] = []
        self._in_speech = False
        self._silence_frames = 0
        self._peak_rms = 0

    def push(self, frame: bytes) -> SpeechTurn | None:
        rms = pcm16_rms(frame)
        is_speech = rms >= self.config.energy_threshold

        if not self._in_speech:
            if is_speech:
                self._candidate_frames.append(frame)
                self._peak_rms = max(self._peak_rms, rms)
                if len(self._candidate_frames) >= self.config.speech_start_frames:
                    self._in_speech = True
                    self._speech_frames = list(self._pre_roll)
                    self._speech_frames.extend(self._candidate_frames)
                    self._pre_roll.clear()
                    self._candidate_frames = []
                    self._silence_frames = 0
            else:
                self._candidate_frames = []
                self._peak_rms = 0
                self._pre_roll.append(frame)
            return None

        self._speech_frames.append(frame)
        self._peak_rms = max(self._peak_rms, rms)
        self._silence_frames = self._silence_frames + 1 if not is_speech else 0

        if len(self._speech_frames) >= self.config.max_utterance_frames:
            return self._finish("max_duration")
        if self._silence_frames >= self.config.silence_end_frames:
            return self._finish("silence")
        return None

    def flush(self) -> SpeechTurn | None:
        if not self._in_speech or not self._speech_frames:
            return None
        return self._finish("flush")

    def _finish(self, reason: str) -> SpeechTurn:
        frames = self._speech_frames
        turn = SpeechTurn(
            pcm=b"".join(frames),
            reason=reason,
            frame_count=len(frames),
            peak_rms=self._peak_rms,
        )
        self._speech_frames = []
        self._candidate_frames = []
        self._in_speech = False
        self._silence_frames = 0
        self._peak_rms = 0
        self._pre_roll.clear()
        return turn
