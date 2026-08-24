from __future__ import annotations

import audioop
import os
import queue
import shutil
import socket
import sys
import subprocess
import tempfile
import threading
import wave
from dataclasses import dataclass
from pathlib import Path
from typing import Iterator


def frame_byte_count(sample_rate: int = 16000, frame_ms: int = 20, sample_width: int = 2) -> int:
    return int(sample_rate * frame_ms / 1000) * sample_width


def pcm16_rms(frame: bytes) -> int:
    if not frame:
        return 0
    return int(audioop.rms(frame, 2))


def chunk_bytes(data: bytes, size: int) -> Iterator[bytes]:
    for offset in range(0, len(data), size):
        chunk = data[offset : offset + size]
        if chunk:
            yield chunk


def normalize_pcm(
    data: bytes,
    in_rate: int,
    in_channels: int,
    in_sample_width: int,
    out_rate: int = 16000,
    out_channels: int = 1,
    out_sample_width: int = 2,
) -> bytes:
    converted = data
    sample_width = in_sample_width
    if sample_width != out_sample_width:
        converted = audioop.lin2lin(converted, sample_width, out_sample_width)
        sample_width = out_sample_width
    if in_channels == 2 and out_channels == 1:
        converted = audioop.tomono(converted, sample_width, 0.5, 0.5)
    elif in_channels != out_channels:
        raise ValueError(f"Unsupported channel conversion: {in_channels} -> {out_channels}")
    if in_rate != out_rate:
        converted, _state = audioop.ratecv(converted, sample_width, out_channels, in_rate, out_rate, None)
    return converted


@dataclass
class WavFrameSource:
    path: Path
    sample_rate: int = 16000
    frame_ms: int = 20

    def frames(self) -> Iterator[bytes]:
        with wave.open(str(self.path), "rb") as wav_file:
            raw = wav_file.readframes(wav_file.getnframes())
            pcm = normalize_pcm(
                raw,
                in_rate=wav_file.getframerate(),
                in_channels=wav_file.getnchannels(),
                in_sample_width=wav_file.getsampwidth(),
                out_rate=self.sample_rate,
                out_channels=1,
                out_sample_width=2,
            )
        yield from chunk_bytes(pcm, frame_byte_count(self.sample_rate, self.frame_ms, 2))


@dataclass
class AlsaFrameSource:
    device: str = "hw:CARD=L6Microphone,DEV=0"
    sample_rate: int = 16000
    frame_ms: int = 20

    def frames(self) -> Iterator[bytes]:
        frame_size = frame_byte_count(self.sample_rate, self.frame_ms, 2)
        cmd = [
            "arecord",
            "-q",
            "-D",
            self.device,
            "-f",
            "S16_LE",
            "-c",
            "1",
            "-r",
            str(self.sample_rate),
            "-t",
            "raw",
        ]
        process = subprocess.Popen(cmd, stdout=subprocess.PIPE)
        try:
            assert process.stdout is not None
            while True:
                frame = process.stdout.read(frame_size)
                if len(frame) != frame_size:
                    break
                yield frame
        finally:
            process.terminate()
            process.wait(timeout=3)


@dataclass
class TcpPcmFrameSource:
    host: str = "127.0.0.1"
    port: int = 17777
    sample_rate: int = 16000
    frame_ms: int = 20

    def frames(self) -> Iterator[bytes]:
        frame_size = frame_byte_count(self.sample_rate, self.frame_ms, 2)
        buffer = bytearray()
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((self.host, self.port))
            server.listen(1)
            conn, _addr = server.accept()
            with conn:
                while True:
                    data = conn.recv(4096)
                    if not data:
                        break
                    buffer.extend(data)
                    while len(buffer) >= frame_size:
                        frame = bytes(buffer[:frame_size])
                        del buffer[:frame_size]
                        yield frame


class BufferedFrameSource:
    def __init__(self, source, max_frames: int = 1000, drop_oldest: bool = True):
        self.source = source
        self.max_frames = max_frames
        self.drop_oldest = drop_oldest
        self._stop = threading.Event()
        self._queue: queue.Queue[bytes | None] = queue.Queue(maxsize=max_frames)
        self._thread: threading.Thread | None = None

    def frames(self) -> Iterator[bytes]:
        self._start()
        try:
            while True:
                frame = self._queue.get()
                if frame is None:
                    break
                yield frame
        finally:
            self._stop.set()

    def clear(self) -> int:
        dropped = 0
        while True:
            try:
                item = self._queue.get_nowait()
            except queue.Empty:
                break
            if item is not None:
                dropped += 1
        return dropped

    def _start(self) -> None:
        if self._thread is not None:
            return
        self._thread = threading.Thread(target=self._produce, name="m260c-audio-capture", daemon=True)
        self._thread.start()

    def _produce(self) -> None:
        try:
            for frame in self.source.frames():
                if self._stop.is_set():
                    break
                try:
                    self._queue.put_nowait(frame)
                except queue.Full:
                    if self.drop_oldest:
                        try:
                            self._queue.get_nowait()
                        except queue.Empty:
                            pass
                        try:
                            self._queue.put_nowait(frame)
                        except queue.Full:
                            pass
        finally:
            try:
                self._queue.put_nowait(None)
            except queue.Full:
                pass


@dataclass
class PcmPlayer:
    device: str = "default"
    sample_rate: int = 24000
    method: str = "auto"

    def play(self, pcm: bytes) -> None:
        if not pcm:
            return
        method = self.method.lower()
        errors: list[str] = []

        if method in {"auto", "alsa"}:
            try:
                if method == "alsa" or self._alsa_playback_available():
                    self._play_alsa(pcm)
                    return
            except Exception as exc:  # pragma: no cover - hardware-dependent path
                errors.append(f"ALSA playback failed: {exc}")
                if method == "alsa":
                    raise

        if method in {"auto", "windows"}:
            try:
                self._play_windows_wsl(pcm)
                return
            except Exception as exc:  # pragma: no cover - host-dependent path
                errors.append(f"Windows playback failed: {exc}")
                if method == "windows":
                    raise

        if method == "disabled":
            return

        print(
            "Audio playback skipped; no usable playback route. "
            + ("; ".join(errors) if errors else "Configure playback.method as 'alsa', 'windows', or 'disabled'."),
            file=sys.stderr,
        )

    def _play_alsa(self, pcm: bytes) -> None:
        cmd = [
            "aplay",
            "-q",
            "-D",
            self.device,
            "-f",
            "S16_LE",
            "-c",
            "1",
            "-r",
            str(self.sample_rate),
            "-t",
            "raw",
        ]
        process = subprocess.Popen(cmd, stdin=subprocess.PIPE)
        try:
            assert process.stdin is not None
            process.stdin.write(pcm)
            process.stdin.close()
            process.wait(timeout=max(3, len(pcm) // (self.sample_rate * 2) + 3))
        finally:
            if process.poll() is None:
                process.terminate()

    def _play_windows_wsl(self, pcm: bytes) -> None:
        if shutil.which("powershell.exe") is None:
            raise RuntimeError("powershell.exe is not available in this WSL environment")

        fd, wav_path = tempfile.mkstemp(prefix="m260c_voice_reply_", suffix=".wav")
        os.close(fd)
        path = Path(wav_path)
        try:
            with wave.open(str(path), "wb") as wav_file:
                wav_file.setnchannels(1)
                wav_file.setsampwidth(2)
                wav_file.setframerate(self.sample_rate)
                wav_file.writeframes(pcm)

            win_path = self._wslpath_to_windows(path)
            command = "$p=$args[0]; $player=New-Object System.Media.SoundPlayer($p); $player.PlaySync()"
            subprocess.run(
                ["powershell.exe", "-NoProfile", "-ExecutionPolicy", "Bypass", "-Command", command, win_path],
                check=True,
                stdout=subprocess.DEVNULL,
                stderr=subprocess.PIPE,
                text=True,
            )
        finally:
            path.unlink(missing_ok=True)

    @staticmethod
    def _wslpath_to_windows(path: Path) -> str:
        if shutil.which("wslpath") is None:
            return str(path)
        result = subprocess.run(["wslpath", "-w", str(path)], check=True, stdout=subprocess.PIPE, text=True)
        return result.stdout.strip()

    @staticmethod
    def _alsa_playback_available() -> bool:
        if shutil.which("aplay") is None:
            return False
        result = subprocess.run(["aplay", "-l"], stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
        return result.returncode == 0 and "no soundcards found" not in (result.stdout + result.stderr).lower()
