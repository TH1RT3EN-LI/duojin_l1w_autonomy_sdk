from __future__ import annotations

import argparse
import json
import os
import sys
import time
import uuid
from dataclasses import dataclass
from typing import Any, Callable
from urllib import error, request


DEFAULT_BASE_URL = "http://127.0.0.1:8765"
SCENE_KEYS = "123456789abcdefghijklmnopqrstuvwxyz"


@dataclass
class HttpResult:
    status: int
    body: dict[str, Any]

    @property
    def ok(self) -> bool:
        return 200 <= self.status < 300 and bool(self.body.get("ok", False))


class VoiceControlHttpClient:
    def __init__(
        self,
        base_url: str = DEFAULT_BASE_URL,
        *,
        timeout_s: float = 5.0,
        opener: Callable[..., Any] | None = None,
    ):
        self.base_url = base_url.rstrip("/")
        self.timeout_s = timeout_s
        self._opener = opener or request.build_opener(request.ProxyHandler({})).open

    def get(self, path: str) -> HttpResult:
        return self._request("GET", path)

    def post(self, path: str, payload: dict[str, Any] | None = None) -> HttpResult:
        return self._request("POST", path, payload or {})

    def _request(self, method: str, path: str, payload: dict[str, Any] | None = None) -> HttpResult:
        request_id = uuid.uuid4().hex
        data = None
        headers = {
            "Accept": "application/json",
            "X-Request-ID": request_id,
        }
        if payload is not None:
            data = json.dumps(payload, ensure_ascii=False).encode("utf-8")
            headers["Content-Type"] = "application/json; charset=utf-8"
        req = request.Request(
            self.base_url + _normal_path(path),
            data=data,
            headers=headers,
            method=method,
        )
        try:
            with self._opener(req, timeout=self.timeout_s) as response:
                return HttpResult(status=int(response.getcode()), body=_decode_json(response.read()))
        except error.HTTPError as exc:
            return HttpResult(status=int(exc.code), body=_decode_json(exc.read()))
        except error.URLError as exc:
            return HttpResult(
                status=0,
                body={
                    "ok": False,
                    "request_id": request_id,
                    "error_code": "connection_failed",
                    "error": {"code": "connection_failed", "message": str(exc.reason)},
                },
            )


def execute_command(client: VoiceControlHttpClient, args: argparse.Namespace) -> HttpResult:
    command = args.command
    if command == "health":
        return client.get("/health")
    if command == "status":
        return client.get("/voice/status")
    if command == "scenes":
        return client.get("/guide/scenes")
    if command == "logs":
        return client.get(f"/logs/latest?limit={max(1, min(100, int(args.log_limit)))}")
    if command == "play":
        if not args.scene_id:
            return _local_error("missing_scene_id", "--scene-id is required for --command play")
        return client.post("/guide/play", {"scene_id": args.scene_id, "force": bool(args.force)})
    if command == "stop-guide":
        return client.post("/guide/stop", {})
    if command == "start-dialogue":
        return client.post("/voice/dialogue/start", _dialogue_payload(args))
    if command == "stop-dialogue":
        return client.post("/voice/dialogue/stop", {})
    if command == "toggle-dialogue":
        return client.post("/voice/dialogue/toggle", _dialogue_payload(args))
    if command == "stop-all":
        return client.post("/voice/stop", {})
    return _local_error("unknown_command", f"Unsupported command: {command}")


def run_interactive(client: VoiceControlHttpClient, args: argparse.Namespace) -> int:
    last_result: HttpResult | None = None
    while True:
        scenes_result = client.get("/guide/scenes")
        status_result = client.get("/voice/status")
        if not args.no_clear and sys.stdout.isatty():
            print("\033[2J\033[H", end="")
        print("M260C Android Entry Simulator")
        print(render_status_bar(status_result.body if status_result.ok else scenes_result.body))
        print("")
        scenes = scenes_result.body.get("scenes", []) if scenes_result.ok else []
        key_to_scene = render_scene_buttons(scenes)
        print("")
        print("[D] 对话模式开关    [X] 全部停止    [G] 停止导览    [L] 最近日志    [R] 刷新    [Q] 退出")
        if last_result is not None:
            print("")
            print(render_result(last_result))
        key = read_key("\n按键: ").lower()
        print("")
        if key == "q":
            return 0
        if key == "r" or not key:
            continue
        if key == "d":
            last_result = client.post("/voice/dialogue/toggle", _dialogue_payload(args))
        elif key == "x":
            last_result = client.post("/voice/stop", {})
        elif key == "g":
            last_result = client.post("/guide/stop", {})
        elif key == "l":
            last_result = client.get(f"/logs/latest?limit={max(1, min(100, int(args.log_limit)))}")
        elif key in key_to_scene:
            last_result = client.post("/guide/play", {"scene_id": key_to_scene[key], "force": bool(args.force)})
        else:
            last_result = _local_error("unknown_key", f"Unknown key: {key}")
        if not sys.stdout.isatty():
            print(render_result(last_result))
            return 0 if last_result.ok else 1
        time.sleep(max(0.0, args.pause_s))


def render_status_bar(status: dict[str, Any]) -> str:
    if not status.get("ok", False):
        code = status.get("error_code") or "unknown"
        message = (status.get("error") or {}).get("message") or status.get("last_error") or ""
        return f"状态: 连接异常 | {code} {message}".strip()
    state = str(status.get("state", "unknown"))
    guide = "播放中" if status.get("guide_playing") else "空闲"
    dialogue = "开启" if status.get("dialogue_running") else "关闭"
    active = status.get("active_scene_id") or "-"
    error_code = status.get("error_code") or "-"
    return f"状态: {state} | 导览: {guide}({active}) | 对话: {dialogue} | 错误: {error_code}"


def render_scene_buttons(scenes: list[dict[str, Any]]) -> dict[str, str]:
    key_to_scene: dict[str, str] = {}
    if not scenes:
        print("没有可显示的景点。")
        return key_to_scene
    for index, scene in enumerate(scenes[: len(SCENE_KEYS)]):
        key = SCENE_KEYS[index]
        key_to_scene[key] = str(scene.get("id", ""))
        title = str(scene.get("title", scene.get("id", "")))
        description = str(scene.get("description", ""))
        ready = "READY" if scene.get("audio_ready") else "NO AUDIO"
        print("+--------------------------------------+")
        print(f"| {key.upper():<2} {title[:24]:<24} {ready:<8} |")
        if description:
            print(f"|    {description[:32]:<32} |")
        print("+--------------------------------------+")
    return key_to_scene


def render_result(result: HttpResult) -> str:
    body = result.body
    request_id = body.get("request_id", "-")
    if result.ok:
        state = body.get("state") or body.get("mode") or body.get("status") or "ok"
        action = body.get("action")
        scene = body.get("scene", {}).get("title") if isinstance(body.get("scene"), dict) else None
        suffix = f" | action={action}" if action else ""
        suffix += f" | scene={scene}" if scene else ""
        return f"HTTP {result.status} OK | request_id={request_id} | state={state}{suffix}"
    error_obj = body.get("error") if isinstance(body.get("error"), dict) else {}
    code = body.get("error_code") or error_obj.get("code") or "unknown_error"
    message = error_obj.get("message") or body.get("last_error") or ""
    return f"HTTP {result.status} FAIL | request_id={request_id} | {code}: {message}"


def read_key(prompt: str) -> str:
    print(prompt, end="", flush=True)
    if not sys.stdin.isatty():
        return sys.stdin.readline().strip()[:1]
    try:
        import termios
        import tty

        fd = sys.stdin.fileno()
        old_settings = termios.tcgetattr(fd)
        try:
            tty.setraw(fd)
            key = sys.stdin.read(1)
            print(key)
            return key
        finally:
            termios.tcsetattr(fd, termios.TCSADRAIN, old_settings)
    except Exception:
        return input().strip()[:1]


def _dialogue_payload(args: argparse.Namespace) -> dict[str, Any]:
    payload: dict[str, Any] = {
        "force": bool(args.force),
        "audio_source": args.audio_source,
        "max_turns": max(0, int(args.max_turns)),
        "max_seconds": max(0.0, float(args.max_seconds)),
    }
    if args.actions_config:
        payload["actions_config"] = args.actions_config
    return payload


def _local_error(code: str, message: str) -> HttpResult:
    return HttpResult(status=0, body={"ok": False, "error_code": code, "error": {"code": code, "message": message}})


def _decode_json(raw: bytes) -> dict[str, Any]:
    try:
        payload = json.loads(raw.decode("utf-8"))
    except Exception as exc:
        return {"ok": False, "error_code": "invalid_response", "error": {"code": "invalid_response", "message": str(exc)}}
    return payload if isinstance(payload, dict) else {"ok": False, "error_code": "invalid_response", "error": {"code": "invalid_response", "message": "Response JSON is not an object"}}


def _normal_path(path: str) -> str:
    return path if path.startswith("/") else f"/{path}"


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(description="Simulate the Android voice entry over HTTP.")
    parser.add_argument("--base-url", default=os.environ.get("M260C_VOICE_BASE_URL", DEFAULT_BASE_URL))
    parser.add_argument(
        "--command",
        choices=[
            "interactive",
            "health",
            "status",
            "scenes",
            "play",
            "stop-guide",
            "start-dialogue",
            "stop-dialogue",
            "toggle-dialogue",
            "stop-all",
            "logs",
        ],
        default="interactive",
    )
    parser.add_argument("--scene-id", default="")
    parser.add_argument("--force", action="store_true")
    parser.add_argument("--audio-source", choices=["alsa", "tcp"], default="alsa")
    parser.add_argument("--max-turns", type=int, default=0)
    parser.add_argument("--max-seconds", type=float, default=0.0)
    parser.add_argument("--actions-config", default="")
    parser.add_argument("--timeout-s", type=float, default=5.0)
    parser.add_argument("--log-limit", type=int, default=20)
    parser.add_argument("--pause-s", type=float, default=0.4)
    parser.add_argument("--no-clear", action="store_true")
    parser.add_argument("--json", action="store_true")
    return parser


def main(argv: list[str] | None = None) -> int:
    parser = build_parser()
    args = parser.parse_args(argv)
    client = VoiceControlHttpClient(args.base_url, timeout_s=args.timeout_s)
    if args.command == "interactive":
        return run_interactive(client, args)
    result = execute_command(client, args)
    if args.json:
        print(json.dumps({"http_status": result.status, "body": result.body}, ensure_ascii=False, indent=2, sort_keys=True))
    else:
        print(render_result(result))
    return 0 if result.ok else 1


if __name__ == "__main__":
    raise SystemExit(main())
