from __future__ import annotations

import argparse
import json
import os
import signal
import subprocess
import threading
import uuid
from dataclasses import dataclass, field
from datetime import datetime
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import parse_qs, urlparse

from .config import load_config_set, load_json, resolve_under, resolve_workspace


SERVICE_NAME = "m260c_voice_control_service"
SERVICE_VERSION = "0.2.0"
MAX_JSON_BODY_BYTES = 64 * 1024
ALLOWED_DIALOGUE_AUDIO_SOURCES = {"alsa", "tcp"}


@dataclass(frozen=True)
class GuideScene:
    id: str
    title: str
    description: str
    text: str
    audio_file: str | None = None
    duration_s: float | None = None
    tags: list[str] = field(default_factory=list)

    def public_dict(self, workspace: Path) -> dict[str, Any]:
        audio_path = self.resolved_audio_path(workspace)
        return {
            "id": self.id,
            "title": self.title,
            "description": self.description,
            "text": self.text,
            "audio_file": self.audio_file,
            "duration_s": self.duration_s,
            "tags": self.tags,
            "audio_ready": bool(audio_path and audio_path.exists()),
        }

    def resolved_audio_path(self, workspace: Path) -> Path | None:
        if not self.audio_file:
            return None
        return resolve_under(workspace, self.audio_file)


class GuideSceneRegistry:
    def __init__(self, scenes: list[GuideScene]):
        self._scenes = list(scenes)
        self._by_id = {scene.id: scene for scene in scenes}
        if len(self._by_id) != len(self._scenes):
            raise ValueError("Guide scene IDs must be unique")

    @classmethod
    def load(cls, workspace: Path, config_path: str | Path | None = None) -> "GuideSceneRegistry":
        path = resolve_guide_scene_config(workspace, config_path)
        payload = load_json(path)
        raw_scenes = payload.get("scenes")
        if not isinstance(raw_scenes, list):
            raise ValueError(f"Guide scenes config requires a scenes array: {path}")
        scenes = []
        for index, raw_scene in enumerate(raw_scenes):
            if not isinstance(raw_scene, dict):
                raise ValueError(f"Guide scene {index} must be an object")
            scene_id = str(raw_scene.get("id", "")).strip()
            title = str(raw_scene.get("title", "")).strip()
            text = str(raw_scene.get("text", "")).strip()
            if not scene_id or not title or not text:
                raise ValueError(f"Guide scene {index} requires non-empty id, title, and text")
            tags = raw_scene.get("tags", [])
            scenes.append(
                GuideScene(
                    id=scene_id,
                    title=title,
                    description=str(raw_scene.get("description", "")).strip(),
                    text=text,
                    audio_file=str(raw_scene["audio_file"]).strip() if raw_scene.get("audio_file") else None,
                    duration_s=float(raw_scene["duration_s"]) if raw_scene.get("duration_s") is not None else None,
                    tags=[str(item) for item in tags] if isinstance(tags, list) else [],
                )
            )
        return cls(scenes)

    def list_public(self, workspace: Path) -> list[dict[str, Any]]:
        return [scene.public_dict(workspace) for scene in self._scenes]

    def get(self, scene_id: str) -> GuideScene | None:
        return self._by_id.get(scene_id)


def resolve_guide_scene_config(workspace: Path, config_path: str | Path | None = None) -> Path:
    if config_path:
        path = Path(config_path).expanduser()
        if path.is_absolute():
            return path
        candidates = [workspace / path, workspace / "config" / path]
        for candidate in candidates:
            if candidate.exists():
                return candidate
        return candidates[-1]
    preferred = workspace / "site_content" / "guide_scenes.json"
    if preferred.exists():
        return preferred
    return workspace / "config" / "guide_scenes.json"


class ControlEventLogger:
    def __init__(self, workspace: Path):
        self.path = workspace / "logs" / "control_service" / "events.jsonl"
        self.path.parent.mkdir(parents=True, exist_ok=True)

    def append(self, event: str, **details: Any) -> None:
        record = {
            "timestamp": datetime.now().astimezone().isoformat(),
            "event": event,
            "details": details,
        }
        with self.path.open("a", encoding="utf-8") as handle:
            handle.write(json.dumps(record, ensure_ascii=False, sort_keys=True) + "\n")

    def latest(self, limit: int = 20) -> list[dict[str, Any]]:
        if not self.path.exists():
            return []
        rows = []
        for line in self.path.read_text(encoding="utf-8").splitlines()[-max(0, limit) :]:
            try:
                payload = json.loads(line)
            except json.JSONDecodeError:
                continue
            if isinstance(payload, dict):
                rows.append(payload)
        return rows


class VoiceControlBackend:
    def __init__(
        self,
        workspace: str | Path | None = None,
        repo_root: str | Path | None = None,
        *,
        guide_config: str | Path | None = None,
        dry_run: bool = False,
    ):
        self.workspace = resolve_workspace(workspace)
        self.repo_root = Path(repo_root).expanduser().resolve() if repo_root else self.workspace.parent
        self.dry_run = dry_run
        self.registry = GuideSceneRegistry.load(self.workspace, guide_config)
        self.configs = load_config_set(self.workspace)
        self.logger = ControlEventLogger(self.workspace)
        self._lock = threading.RLock()
        self._mode = "idle"
        self._active_scene_id: str | None = None
        self._guide_process: subprocess.Popen | None = None
        self._dialogue_process: subprocess.Popen | None = None
        self._guide_stdout_path: Path | None = None
        self._guide_stderr_path: Path | None = None
        self._dialogue_stdout_path: Path | None = None
        self._dialogue_stderr_path: Path | None = None
        self._last_error: str | None = None
        self._last_session_path: str | None = None

    def health(self) -> dict[str, Any]:
        return {
            "ok": True,
            "service": SERVICE_NAME,
            "version": SERVICE_VERSION,
            "status": "ok",
            "state": self._mode,
            "timestamp": datetime.now().astimezone().isoformat(),
            "workspace": str(self.workspace),
            "dry_run": self.dry_run,
            "guide_scene_count": len(self.registry.list_public(self.workspace)),
        }

    def status(self) -> dict[str, Any]:
        with self._lock:
            self._refresh_processes_locked()
            active_job = None
            if self._active_scene_id:
                active_job = {"type": "guide", "scene_id": self._active_scene_id}
            if self._dialogue_running_locked():
                active_job = {"type": "dialogue"}
            guide_playing = self._guide_playing_locked()
            dialogue_running = self._dialogue_running_locked()
            return {
                "ok": True,
                "state": self._mode,
                "mode": self._mode,
                "busy": guide_playing or dialogue_running,
                "active_job": active_job,
                "active_scene_id": self._active_scene_id,
                "dialogue_running": dialogue_running,
                "guide_playing": guide_playing,
                "allowed_actions": {
                    "play_guide": not dialogue_running,
                    "stop_guide": guide_playing,
                    "start_dialogue": not guide_playing and not dialogue_running,
                    "stop_dialogue": dialogue_running,
                    "force_takeover": guide_playing or dialogue_running,
                },
                "last_error": self._last_error,
                "error_code": self._last_error.split(":", 1)[0] if self._last_error else None,
                "last_session_path": self._last_session_path,
                "process_logs": self._process_logs_locked(),
                "control_log": str(self.logger.path),
                "timestamp": datetime.now().astimezone().isoformat(),
            }

    def list_scenes(self) -> dict[str, Any]:
        scenes = self.registry.list_public(self.workspace)
        return {"ok": True, "count": len(scenes), "scenes": scenes}

    def play_guide(self, scene_id: str, *, force: bool = False, request_id: str | None = None) -> tuple[int, dict[str, Any]]:
        scene_id = scene_id.strip()
        if not scene_id:
            return 400, self._error("missing_scene_id", "Guide playback requires a non-empty scene_id.")
        with self._lock:
            self._refresh_processes_locked()
            scene = self.registry.get(scene_id)
            if scene is None:
                return 404, self._error("scene_not_found", f"Unknown guide scene: {scene_id}")
            if self._dialogue_running_locked():
                if not force:
                    return 409, self._error("dialogue_running", "Stop dialogue mode before starting guide playback, or pass force=true.")
                self._stop_dialogue_locked(reason="guide_force_start")
            self._stop_guide_locked(reason="replace_guide")
            if self.dry_run:
                self._mode = "guide_playing"
                self._active_scene_id = scene.id
                self._last_error = None
                self.logger.append("guide_play_started", scene_id=scene.id, dry_run=True, request_id=request_id)
                return 200, {"ok": True, "state": self._mode, "mode": self._mode, "scene": scene.public_dict(self.workspace), "dry_run": True}
            audio_path = scene.resolved_audio_path(self.workspace)
            if audio_path is None or not audio_path.exists():
                return 409, self._error("guide_audio_missing", f"Guide scene {scene.id} has no playable audio file.", scene=scene.public_dict(self.workspace))
            try:
                self._guide_process, self._guide_stdout_path, self._guide_stderr_path = self._start_logged_process(
                    self._guide_command(audio_path),
                    prefix="guide",
                )
            except Exception as exc:
                return 500, self._set_error("guide_play_failed", f"{type(exc).__name__}: {exc}")
            self._mode = "guide_playing"
            self._active_scene_id = scene.id
            self._last_error = None
            self.logger.append(
                "guide_play_started",
                scene_id=scene.id,
                audio_file=str(audio_path),
                dry_run=False,
                request_id=request_id,
                stdout_log=str(self._guide_stdout_path) if self._guide_stdout_path else None,
                stderr_log=str(self._guide_stderr_path) if self._guide_stderr_path else None,
            )
            return 200, {
                "ok": True,
                "state": self._mode,
                "mode": self._mode,
                "scene": scene.public_dict(self.workspace),
                "process_logs": self._process_logs_locked(),
            }

    def stop_guide(self) -> tuple[int, dict[str, Any]]:
        with self._lock:
            stopped = self._stop_guide_locked(reason="api_stop")
            return 200, {"ok": True, "stopped": stopped, **self.status()}

    def start_dialogue(self, options: dict[str, Any] | None = None, *, request_id: str | None = None) -> tuple[int, dict[str, Any]]:
        try:
            options = _normalize_dialogue_options(dict(options or {}))
        except ValueError as exc:
            return 400, self._error("invalid_dialogue_options", str(exc))
        with self._lock:
            self._refresh_processes_locked()
            if self._dialogue_running_locked():
                return 409, self._error("dialogue_running", "Dialogue mode is already running.")
            if self._guide_playing_locked():
                if not bool(options.get("force", False)):
                    return 409, self._error("guide_playing", "Stop guide playback before starting dialogue mode, or pass force=true.")
                self._stop_guide_locked(reason="dialogue_force_start")
            command = self._dialogue_command(options)
            if self.dry_run:
                self._mode = "dialogue_active"
                self._last_error = None
                self.logger.append("dialogue_started", command=command, dry_run=True, request_id=request_id)
                return 200, {"ok": True, "state": self._mode, "mode": self._mode, "command": command, "dry_run": True}
            try:
                self._dialogue_process, self._dialogue_stdout_path, self._dialogue_stderr_path = self._start_logged_process(
                    command,
                    prefix="dialogue",
                )
            except Exception as exc:
                return 500, self._set_error("dialogue_start_failed", f"{type(exc).__name__}: {exc}")
            self._mode = "dialogue_active"
            self._last_error = None
            self.logger.append(
                "dialogue_started",
                command=command,
                dry_run=False,
                request_id=request_id,
                stdout_log=str(self._dialogue_stdout_path) if self._dialogue_stdout_path else None,
                stderr_log=str(self._dialogue_stderr_path) if self._dialogue_stderr_path else None,
            )
            return 200, {"ok": True, "state": self._mode, "mode": self._mode, "command": command, "process_logs": self._process_logs_locked()}

    def stop_dialogue(self) -> tuple[int, dict[str, Any]]:
        with self._lock:
            stopped = self._stop_dialogue_locked(reason="api_stop")
            return 200, {"ok": True, "stopped": stopped, **self.status()}

    def toggle_dialogue(self, options: dict[str, Any] | None = None, *, request_id: str | None = None) -> tuple[int, dict[str, Any]]:
        with self._lock:
            self._refresh_processes_locked()
            running = self._dialogue_running_locked()
        if running:
            status, body = self.stop_dialogue()
            body["action"] = "stopped"
            return status, body
        status, body = self.start_dialogue(options, request_id=request_id)
        if status == 200:
            body["action"] = "started"
        return status, body

    def stop_all(self) -> tuple[int, dict[str, Any]]:
        with self._lock:
            guide_stopped = self._stop_guide_locked(reason="api_stop_all")
            dialogue_stopped = self._stop_dialogue_locked(reason="api_stop_all")
            return 200, {"ok": True, "stopped": guide_stopped or dialogue_stopped, "guide_stopped": guide_stopped, "dialogue_stopped": dialogue_stopped, **self.status()}

    def latest_logs(self, limit: int = 20) -> dict[str, Any]:
        return {
            "ok": True,
            "control_log": str(self.logger.path),
            "events": self.logger.latest(limit=limit),
            "latest_session_path": self._latest_session_path(),
        }

    def _guide_command(self, audio_path: Path) -> list[str]:
        playback = self.configs.get("audio", {}).get("playback", {})
        method = str(playback.get("method", "alsa")).lower()
        if method == "disabled":
            raise RuntimeError("playback.method is disabled")
        device = str(playback.get("alsa_device", "default"))
        return ["aplay", "-q", "-D", device, str(audio_path)]

    def _dialogue_command(self, options: dict[str, Any]) -> list[str]:
        command = [str(self.workspace / "scripts" / "run_voice_agent.sh"), "--audio-source", str(options.get("audio_source", "alsa"))]
        max_turns = int(options.get("max_turns", 0) or 0)
        max_seconds = float(options.get("max_seconds", 0) or 0)
        actions_config = str(options.get("actions_config", "") or "")
        if max_turns > 0:
            command.extend(["--max-turns", str(max_turns)])
        if max_seconds > 0:
            command.extend(["--max-seconds", str(max_seconds)])
        if actions_config:
            command.extend(["--actions-config", actions_config])
        return command

    def _start_logged_process(self, command: list[str], *, prefix: str) -> tuple[subprocess.Popen, Path, Path]:
        log_dir = self.workspace / "logs" / "control_service"
        log_dir.mkdir(parents=True, exist_ok=True)
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
        stdout_path = log_dir / f"{prefix}_{stamp}.stdout.log"
        stderr_path = log_dir / f"{prefix}_{stamp}.stderr.log"
        stdout_handle = stdout_path.open("w", encoding="utf-8")
        stderr_handle = stderr_path.open("w", encoding="utf-8")
        try:
            process = subprocess.Popen(
                command,
                cwd=str(self.workspace),
                stdout=stdout_handle,
                stderr=stderr_handle,
                text=True,
                start_new_session=True,
            )
        finally:
            stdout_handle.close()
            stderr_handle.close()
        return process, stdout_path, stderr_path

    def _refresh_processes_locked(self) -> None:
        if self._guide_process is not None and self._guide_process.poll() is not None:
            returncode = self._guide_process.returncode
            self.logger.append(
                "guide_play_finished",
                scene_id=self._active_scene_id,
                returncode=returncode,
                stderr_tail=_tail_text(self._guide_stderr_path),
            )
            self._guide_process = None
            self._active_scene_id = None
            if self._mode == "guide_playing":
                self._mode = "idle" if returncode == 0 else "error"
                self._last_error = None if returncode == 0 else f"guide playback exited with {returncode}"
        if self._dialogue_process is not None and self._dialogue_process.poll() is not None:
            returncode = self._dialogue_process.returncode
            self._last_session_path = _session_path_from_file(self._dialogue_stdout_path) or self._last_session_path
            self.logger.append(
                "dialogue_finished",
                returncode=returncode,
                session_path=self._last_session_path,
                stdout_log=str(self._dialogue_stdout_path) if self._dialogue_stdout_path else None,
                stderr_log=str(self._dialogue_stderr_path) if self._dialogue_stderr_path else None,
                stderr_tail=_tail_text(self._dialogue_stderr_path),
            )
            self._dialogue_process = None
            if self._mode == "dialogue_active":
                self._mode = "idle" if returncode == 0 else "error"
                self._last_error = None if returncode == 0 else f"dialogue exited with {returncode}"

    def _stop_guide_locked(self, *, reason: str) -> bool:
        stopped = False
        if self._guide_process is not None and self._guide_process.poll() is None:
            _terminate_process_group(self._guide_process)
            stopped = True
        if self._mode == "guide_playing" or self._active_scene_id is not None:
            stopped = True
        if stopped:
            self.logger.append("guide_play_stopped", scene_id=self._active_scene_id, reason=reason)
        self._guide_process = None
        self._active_scene_id = None
        if self._mode == "guide_playing":
            self._mode = "idle"
        return stopped

    def _stop_dialogue_locked(self, *, reason: str) -> bool:
        stopped = False
        if self._dialogue_process is not None and self._dialogue_process.poll() is None:
            _terminate_process_group(self._dialogue_process)
            stopped = True
        self._last_session_path = _session_path_from_file(self._dialogue_stdout_path) or self._last_session_path
        if self._mode == "dialogue_active":
            stopped = True
        if stopped:
            self.logger.append(
                "dialogue_stopped",
                reason=reason,
                session_path=self._last_session_path,
                stdout_log=str(self._dialogue_stdout_path) if self._dialogue_stdout_path else None,
                stderr_log=str(self._dialogue_stderr_path) if self._dialogue_stderr_path else None,
            )
        self._dialogue_process = None
        if self._mode == "dialogue_active":
            self._mode = "idle"
        return stopped

    def _dialogue_running_locked(self) -> bool:
        return self._mode == "dialogue_active" and (self.dry_run or (self._dialogue_process is not None and self._dialogue_process.poll() is None))

    def _guide_playing_locked(self) -> bool:
        return self._mode == "guide_playing" and (self.dry_run or (self._guide_process is not None and self._guide_process.poll() is None))

    def _set_error(self, code: str, message: str) -> dict[str, Any]:
        self._mode = "error"
        self._last_error = f"{code}: {message}"
        self.logger.append("error", code=code, message=message)
        return self._error(code, message)

    @staticmethod
    def _error(code: str, message: str, **extra: Any) -> dict[str, Any]:
        payload = {"ok": False, "error_code": code, "error": {"code": code, "message": message}}
        payload.update(extra)
        return payload

    def _latest_session_path(self) -> str | None:
        root = self.workspace / "logs" / "voice_agent"
        candidates = sorted(root.glob("*/session.jsonl"))
        return str(candidates[-1]) if candidates else None

    def _process_logs_locked(self) -> dict[str, str | None]:
        return {
            "guide_stdout": str(self._guide_stdout_path) if self._guide_stdout_path else None,
            "guide_stderr": str(self._guide_stderr_path) if self._guide_stderr_path else None,
            "dialogue_stdout": str(self._dialogue_stdout_path) if self._dialogue_stdout_path else None,
            "dialogue_stderr": str(self._dialogue_stderr_path) if self._dialogue_stderr_path else None,
        }


class VoiceControlRequestHandler(BaseHTTPRequestHandler):
    backend: VoiceControlBackend

    def do_OPTIONS(self) -> None:
        self.send_response(204)
        self._send_common_headers(content_length=0)
        self.end_headers()

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        request_id = self._request_id()
        if parsed.path == "/health":
            self._send_json(200, self.backend.health(), request_id=request_id)
        elif parsed.path == "/voice/status":
            self._send_json(200, self.backend.status(), request_id=request_id)
        elif parsed.path == "/guide/scenes":
            self._send_json(200, self.backend.list_scenes(), request_id=request_id)
        elif parsed.path == "/logs/latest":
            query = parse_qs(parsed.query)
            limit = _bounded_int(query.get("limit", ["20"])[0], default=20, minimum=1, maximum=100)
            self._send_json(200, self.backend.latest_logs(limit=limit), request_id=request_id)
        else:
            self._send_json(404, VoiceControlBackend._error("not_found", f"Unknown endpoint: {parsed.path}"), request_id=request_id)

    def do_POST(self) -> None:
        parsed = urlparse(self.path)
        payload, error_status, error_body = self._read_json_body()
        request_id = self._request_id(payload)
        if error_status is not None and error_body is not None:
            self._send_json(error_status, error_body, request_id=request_id)
            return
        if parsed.path == "/guide/play":
            status, body = self.backend.play_guide(str(payload.get("scene_id", "")), force=_as_bool(payload.get("force", False)), request_id=request_id)
            self._send_json(status, body, request_id=request_id)
        elif parsed.path == "/guide/stop":
            status, body = self.backend.stop_guide()
            self._send_json(status, body, request_id=request_id)
        elif parsed.path == "/voice/dialogue/start":
            status, body = self.backend.start_dialogue(payload, request_id=request_id)
            self._send_json(status, body, request_id=request_id)
        elif parsed.path == "/voice/dialogue/toggle":
            status, body = self.backend.toggle_dialogue(payload, request_id=request_id)
            self._send_json(status, body, request_id=request_id)
        elif parsed.path == "/voice/dialogue/stop":
            status, body = self.backend.stop_dialogue()
            self._send_json(status, body, request_id=request_id)
        elif parsed.path == "/voice/stop":
            status, body = self.backend.stop_all()
            self._send_json(status, body, request_id=request_id)
        else:
            self._send_json(404, VoiceControlBackend._error("not_found", f"Unknown endpoint: {parsed.path}"), request_id=request_id)

    def log_message(self, format: str, *args: Any) -> None:
        return

    def _read_json_body(self) -> tuple[dict[str, Any], int | None, dict[str, Any] | None]:
        raw_length = self.headers.get("Content-Length")
        if not raw_length:
            return {}, None, None
        try:
            length = int(raw_length)
        except ValueError:
            return {}, 400, VoiceControlBackend._error("invalid_content_length", "Content-Length must be an integer.")
        if length <= 0:
            return {}, None, None
        if length > MAX_JSON_BODY_BYTES:
            return {}, 413, VoiceControlBackend._error("payload_too_large", f"JSON request body must be at most {MAX_JSON_BODY_BYTES} bytes.")
        try:
            payload = json.loads(self.rfile.read(length).decode("utf-8"))
        except json.JSONDecodeError:
            return {}, 400, VoiceControlBackend._error("invalid_json", "Request body must be valid JSON.")
        except UnicodeDecodeError:
            return {}, 400, VoiceControlBackend._error("invalid_encoding", "Request body must be UTF-8 JSON.")
        if not isinstance(payload, dict):
            return {}, 400, VoiceControlBackend._error("invalid_json_object", "Request body must be a JSON object.")
        return payload, None, None

    def _request_id(self, payload: dict[str, Any] | None = None) -> str | None:
        header_value = self.headers.get("X-Request-ID", "").strip()
        if header_value:
            return header_value[:128]
        body_value = str((payload or {}).get("request_id", "")).strip()
        return body_value[:128] if body_value else None

    def _send_common_headers(self, *, content_length: int) -> None:
        self.send_header("Content-Length", str(content_length))
        self.send_header("Access-Control-Allow-Origin", "*")
        self.send_header("Access-Control-Allow-Methods", "GET, POST, OPTIONS")
        self.send_header("Access-Control-Allow-Headers", "Content-Type, X-Request-ID")
        self.send_header("Cache-Control", "no-store")

    def _send_json(self, status: int, payload: dict[str, Any], *, request_id: str | None = None) -> None:
        data = json.dumps(with_request_id(payload, request_id=request_id), ensure_ascii=False, sort_keys=True).encode("utf-8")
        self.send_response(status)
        self.send_header("Content-Type", "application/json; charset=utf-8")
        self._send_common_headers(content_length=len(data))
        self.end_headers()
        self.wfile.write(data)


def create_server(backend: VoiceControlBackend, host: str, port: int) -> ThreadingHTTPServer:
    class BoundHandler(VoiceControlRequestHandler):
        pass

    BoundHandler.backend = backend
    return ThreadingHTTPServer((host, port), BoundHandler)


def with_request_id(payload: dict[str, Any], *, request_id: str | None = None) -> dict[str, Any]:
    response = dict(payload)
    response.setdefault("request_id", request_id or uuid.uuid4().hex)
    response.setdefault("response_timestamp", datetime.now().astimezone().isoformat())
    return response


def _terminate_process_group(process: subprocess.Popen) -> None:
    try:
        os.killpg(process.pid, signal.SIGTERM)
    except Exception:
        process.terminate()
    try:
        process.wait(timeout=3)
    except subprocess.TimeoutExpired:
        try:
            os.killpg(process.pid, signal.SIGKILL)
        except Exception:
            process.kill()
        process.wait(timeout=3)


def _session_path_from_output(output: str) -> str | None:
    for line in output.splitlines():
        if "Log:" not in line:
            continue
        candidate = line.split("Log:", 1)[1].strip()
        if candidate.endswith("session.jsonl"):
            return candidate
    return None


def _session_path_from_file(path: Path | None) -> str | None:
    if path is None or not path.exists():
        return None
    return _session_path_from_output(path.read_text(encoding="utf-8", errors="replace"))


def _tail_text(path: Path | None, limit: int = 2000) -> str:
    if path is None or not path.exists():
        return ""
    text = path.read_text(encoding="utf-8", errors="replace")
    return text[-limit:]


def _as_bool(value: Any) -> bool:
    if isinstance(value, bool):
        return value
    if isinstance(value, (int, float)):
        return bool(value)
    if isinstance(value, str):
        return value.strip().lower() in {"1", "true", "yes", "y", "on"}
    return False


def _bounded_int(value: Any, *, default: int, minimum: int, maximum: int) -> int:
    try:
        parsed = int(value)
    except (TypeError, ValueError):
        return default
    return min(max(parsed, minimum), maximum)


def _nonnegative_int_option(options: dict[str, Any], name: str, *, default: int = 0, maximum: int = 1000) -> int:
    value = options.get(name, default)
    if value in ("", None):
        return default
    try:
        parsed = int(value)
    except (TypeError, ValueError) as exc:
        raise ValueError(f"{name} must be an integer") from exc
    if parsed < 0 or parsed > maximum:
        raise ValueError(f"{name} must be between 0 and {maximum}")
    return parsed


def _nonnegative_float_option(options: dict[str, Any], name: str, *, default: float = 0.0, maximum: float = 24 * 60 * 60) -> float:
    value = options.get(name, default)
    if value in ("", None):
        return default
    try:
        parsed = float(value)
    except (TypeError, ValueError) as exc:
        raise ValueError(f"{name} must be a number") from exc
    if parsed < 0 or parsed > maximum:
        raise ValueError(f"{name} must be between 0 and {maximum:g}")
    return parsed


def _normalize_dialogue_options(options: dict[str, Any]) -> dict[str, Any]:
    audio_source = str(options.get("audio_source", "alsa") or "alsa").strip().lower()
    if audio_source not in ALLOWED_DIALOGUE_AUDIO_SOURCES:
        allowed = ", ".join(sorted(ALLOWED_DIALOGUE_AUDIO_SOURCES))
        raise ValueError(f"audio_source must be one of: {allowed}")
    actions_config = str(options.get("actions_config", "") or "").strip()
    if actions_config:
        path = Path(actions_config)
        if path.is_absolute() or ".." in path.parts:
            raise ValueError("actions_config must be a workspace config filename or relative path without '..'")
    return {
        "force": _as_bool(options.get("force", False)),
        "audio_source": audio_source,
        "max_turns": _nonnegative_int_option(options, "max_turns", default=0),
        "max_seconds": _nonnegative_float_option(options, "max_seconds", default=0.0),
        "actions_config": actions_config,
    }


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run the Android/WSL voice control HTTP service.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=8765)
    parser.add_argument("--guide-config", default="")
    parser.add_argument("--dry-run", action="store_true", help="Do not start audio/dialogue subprocesses; useful for Android UI development.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    backend = VoiceControlBackend(
        workspace,
        repo_root,
        guide_config=args.guide_config or None,
        dry_run=args.dry_run,
    )
    server = create_server(backend, args.host, args.port)
    print(f"{SERVICE_NAME} listening on http://{args.host}:{args.port} dry_run={str(args.dry_run).lower()}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
