from __future__ import annotations

import argparse
from http.server import ThreadingHTTPServer
from pathlib import Path
from typing import Any
from urllib.parse import urlparse

from .config import resolve_workspace
from .voice_control_service import SERVICE_NAME, VoiceControlBackend, VoiceControlRequestHandler


WEB_PORT = 7447
WEB_STATIC_DIR = Path(__file__).resolve().parent / "web_remote"
STATIC_ROUTES = {
    "/": "index.html",
    "/index.html": "index.html",
    "/app.css": "app.css",
    "/app.js": "app.js",
}
CONTENT_TYPES = {
    ".html": "text/html; charset=utf-8",
    ".css": "text/css; charset=utf-8",
    ".js": "application/javascript; charset=utf-8",
}


class VoiceControlWebRequestHandler(VoiceControlRequestHandler):
    static_root: Path = WEB_STATIC_DIR

    def do_GET(self) -> None:
        parsed = urlparse(self.path)
        route = STATIC_ROUTES.get(parsed.path)
        if route is not None:
            self._send_static(route)
            return
        if parsed.path == "/favicon.ico":
            self.send_response(204)
            self._send_common_headers(content_length=0)
            self.end_headers()
            return
        super().do_GET()

    def _send_static(self, route: str) -> None:
        path = self.static_root / route
        try:
            data = path.read_bytes()
        except FileNotFoundError:
            self._send_json(404, VoiceControlBackend._error("static_not_found", f"Missing web asset: {route}"))
            return
        content_type = CONTENT_TYPES.get(path.suffix, "application/octet-stream")
        self.send_response(200)
        self.send_header("Content-Type", content_type)
        self._send_common_headers(content_length=len(data))
        self.end_headers()
        self.wfile.write(data)


def create_web_server(backend: VoiceControlBackend, host: str, port: int, *, static_root: Path | None = None) -> ThreadingHTTPServer:
    class BoundHandler(VoiceControlWebRequestHandler):
        pass

    BoundHandler.backend = backend
    BoundHandler.static_root = (static_root or WEB_STATIC_DIR).resolve()
    return ThreadingHTTPServer((host, port), BoundHandler)


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run the browser-based M260C voice remote and HTTP control API.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--host", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=WEB_PORT)
    parser.add_argument("--guide-config", default="")
    parser.add_argument("--static-root", default="")
    parser.add_argument("--dry-run", action="store_true", help="Do not start audio/dialogue subprocesses; useful for browser UI development.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    backend = VoiceControlBackend(
        workspace,
        repo_root,
        guide_config=args.guide_config or None,
        dry_run=args.dry_run,
    )
    static_root = Path(args.static_root).expanduser().resolve() if args.static_root else None
    server = create_web_server(backend, args.host, args.port, static_root=static_root)
    print(f"{SERVICE_NAME}_web listening on http://{args.host}:{args.port} dry_run={str(args.dry_run).lower()}")
    try:
        server.serve_forever()
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
