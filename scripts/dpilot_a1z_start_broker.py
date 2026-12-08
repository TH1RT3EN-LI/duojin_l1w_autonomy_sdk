#!/usr/bin/env python3
"""Local RK3588 broker: report adapter presence and explicitly start one service."""
import argparse
import json
import os
from pathlib import Path
import socketserver
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler

USB_ROOT = Path('/sys/bus/usb/devices')
SERVICE = 'a1z-controller.service'
FAILURE_NOTICE_SECONDS = 5.0


def adapter_count(root=USB_ROOT):
    count = 0
    for device in root.iterdir():
        try:
            vid = (device / 'idVendor').read_text().strip().lower()
            pid = (device / 'idProduct').read_text().strip().lower()
            count += (vid, pid) == ('a8fa', '8598')
        except (FileNotFoundError, NotADirectoryError):
            continue
    return count


def service_state():
    result = subprocess.run(['/usr/bin/systemctl', 'show', SERVICE, '--property=ActiveState', '--value'],
                            capture_output=True, text=True, timeout=3, check=True)
    value = result.stdout.strip()
    if value not in ('inactive', 'activating', 'active', 'deactivating', 'failed'):
        raise ValueError('unknown service state')
    return value


def snapshot():
    count = adapter_count()
    state = service_state()
    return {'adapter_count': count, 'service_state': state, 'can_start': count == 1 and state == 'inactive'}


class Handler(BaseHTTPRequestHandler):
    def log_message(self, *_args):
        pass

    def reply(self, code, data):
        body = json.dumps(data).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def do_GET(self):
        if self.path != '/status':
            self.reply(404, {'ok': False})
            return
        try:
            with self.server.start_lock:
                current = self.server.status()
                if current['service_state'] != 'inactive':
                    self.server.start_requested = False
                if self.server.start_requested:
                    current['can_start'] = False
                self.reply(200, {'ok': True, **current})
        except (OSError, ValueError, subprocess.SubprocessError):
            self.reply(503, {'ok': False})

    def do_POST(self):
        if self.path not in ('/start', '/restart') or self.headers.get_content_type() != 'application/json' or self.headers.get('Transfer-Encoding'):
            self.reply(400, {'ok': False})
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 0 < length <= 256:
                raise ValueError()
            self.connection.settimeout(3)
            body = json.loads(self.rfile.read(length))
            if not isinstance(body, dict) or set(body) != {'confirm'} or body['confirm'] is not True:
                raise ValueError()
        except (OSError, ValueError, TypeError):
            self.reply(400, {'ok': False})
            return
        with self.server.start_lock:
            try:
                current = snapshot()
                restarting = self.path == '/restart'
                allowed = (current['adapter_count'] == 1 and current['service_state'] == 'active') if restarting else current['can_start']
                if not allowed or self.server.start_requested:
                    self.reply(409, {'ok': False, 'execution': 'rejected'})
                    return
                self.server.start_requested = True
                if restarting:
                    try:
                        subprocess.run(['/usr/bin/sudo', '-n', '/usr/bin/systemctl', 'stop', SERVICE],
                                       capture_output=True, timeout=25, check=True)
                        current = snapshot()
                    except (OSError, ValueError, subprocess.SubprocessError):
                        self.server.start_requested = False
                        self.reply(503, {'ok': False, 'execution': 'stop_unknown', 'error': '停止未确认，请检查服务状态'})
                        return
                    if not current['can_start']:
                        self.server.start_requested = False
                        self.reply(409, {'ok': False, 'execution': 'stopped_only', 'error': '停止后未满足启动条件'})
                        return
                subprocess.run(['/usr/bin/sudo', '-n', '/usr/bin/systemctl', 'start', '--no-block', SERVICE],
                               capture_output=True, timeout=5, check=True)
                self.reply(200, {'ok': True, 'accepted': True})
            except (OSError, ValueError, subprocess.SubprocessError):
                self.reply(503, {'ok': False, 'execution': 'unknown'})


class Server(socketserver.ThreadingMixIn, socketserver.UnixStreamServer):
    daemon_threads = True
    def __init__(self, path):
        self.start_lock = threading.Lock()
        self.start_requested = False
        self.failed_since = None
        super().__init__(path, Handler)

    def status(self):
        """Keep a failure visible, then clear systemd's failed state only."""
        current = snapshot()
        if current['service_state'] != 'failed':
            self.failed_since = None
            return current
        now = time.monotonic()
        if self.failed_since is None:
            self.failed_since = now
        elif now - self.failed_since >= FAILURE_NOTICE_SECONDS:
            try:
                subprocess.run(['/usr/bin/sudo', '-n', '/usr/bin/systemctl', 'reset-failed', SERVICE],
                               capture_output=True, timeout=5, check=True)
                current = snapshot()
            except (OSError, ValueError, subprocess.SubprocessError) as exc:
                print(f'A1Z failure reset failed: {exc}', file=sys.stderr, flush=True)
            # Retry no more often than the notice period, including when
            # systemd still reports failed or the result cannot be read.
            self.failed_since = now if current['service_state'] == 'failed' else None
        return current


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--socket', required=True)
    args = parser.parse_args()
    path = Path(args.socket)
    path.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
    # systemd owns this path; never replace an already-listening socket.
    if path.exists():
        import socket
        probe = socket.socket(socket.AF_UNIX)
        try:
            probe.settimeout(1)
            probe.connect(str(path))
        except ConnectionRefusedError:
            path.unlink()
        else:
            raise RuntimeError('broker already running')
        finally:
            probe.close()
    os.umask(0o077)
    with Server(str(path)) as server:
        os.chmod(path, 0o600)
        server.serve_forever()


if __name__ == '__main__':
    main()
