#!/usr/bin/env python3
"""LAN relay for preview reads and narrowly scoped vision settings."""
import argparse
import http.client
import hmac
import json
import math
import os
from pathlib import Path
import socket
import threading
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from urllib.parse import urlsplit

ALLOWED = frozenset(('/api/status', '/api/gripper', '/api/arm-actions', '/stream.mjpg'))
MAX_JSON = 64 * 1024


class RelayHandler(BaseHTTPRequestHandler):
    protocol_version = 'HTTP/1.1'

    def do_POST(self):
        if self.path in ('/api/arm-actions', '/api/arm-control', '/api/arm-collision'):
            self.handle_arm_action()
            return
        if self.path in ('/api/arm-startup', '/api/arm-restart'):
            self.handle_arm_start()
            return
        if self.path in ('/api/gripper', '/api/gripper/recheck'):
            self.handle_gripper()
            return
        if self.path != '/api/vision':
            self.send_error(404)
            return
        origin = self.headers.get('Origin')
        if (self.headers.get_content_type() != 'application/json' or
                (origin and urlsplit(origin).netloc != self.headers.get('Host')) or
                self.headers.get('Transfer-Encoding')):
            self.send_error(403)
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 0 < length <= 256:
                raise ValueError('invalid length')
            self.connection.settimeout(5)
            data = json.loads(self.rfile.read(length))
            allowed = {'view': ('overview', 'stitch', 'left', 'right'),
                       'segmenter': ('efficienttam', 'mobile-sam', 'sam-vit-b')}
            if not isinstance(data, dict) or len(data) != 1:
                raise ValueError('invalid setting')
            key, value = next(iter(data.items()))
            if key in ('auto_release_enabled', 'detect_when_open', 'show_edges', 'show_hands', 'show_masks'):
                if type(value) is not bool:
                    raise ValueError('invalid detection override')
            elif key == 'camera':
                fields = {'exposure': {'exposure', 'gain'}, 'white_balance': {'white_balance'}}
                if (not isinstance(value, dict) or not isinstance(value.get('group'), str)
                        or value['group'] not in fields or type(value.get('auto')) is not bool):
                    raise ValueError('invalid camera setting')
                numbers = set() if value['auto'] else fields[value['group']]
                if set(value) != {'auto', 'group'} | numbers or any(
                        type(value[k]) not in (int, float) or not 0 < value[k] <= 1e7 for k in numbers):
                    raise ValueError('invalid manual camera setting')
            elif key == 'preview_fps':
                if type(value) is not int or value not in (2, 5, 10):
                    raise ValueError('invalid preview frame rate')
            elif key not in allowed or value not in allowed[key]:
                raise ValueError('invalid setting')
        except (ValueError, TypeError, OSError):
            self.send_error(400)
            return
        headers = {'Content-Type': 'application/json', 'Connection': 'close'}
        if key == 'auto_release_enabled':
            provided = self.headers.get('Authorization', '')
            if len(self.server.gripper_token) < 16 or not hmac.compare_digest(
                    provided.encode(), ('Bearer ' + self.server.gripper_token).encode()):
                self.respond_json(403, {'ok': False, 'error': '控制未授权'})
                return
            headers['Origin'] = f'http://127.0.0.1:{self.server.upstream_port}'
        upstream = http.client.HTTPConnection('127.0.0.1', self.server.upstream_port, timeout=5)
        try:
            body = json.dumps(data, separators=(',', ':')).encode()
            upstream.request('POST', '/api/vision', body=body, headers=headers)
            response = upstream.getresponse()
            result = response.read(MAX_JSON + 1)
            if key == 'camera' and response.status in (400, 503) and len(result) <= MAX_JSON:
                self.respond_json(response.status, json.loads(result))
                return
            if len(result) > MAX_JSON or response.status != 200:
                self.send_error(502)
                return
            self.send_response(200)
            self.send_header('Content-Type', 'application/json')
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Content-Length', str(len(result)))
            self.end_headers()
            self.wfile.write(result)
        except (OSError, http.client.HTTPException):
            self.close_connection = True
        finally:
            upstream.close()

    def respond_json(self, code, payload):
        body = json.dumps(payload, ensure_ascii=False, allow_nan=False).encode('utf-8')
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.send_header('Cache-Control', 'no-store')
        self.send_header('Connection', 'close')
        self.end_headers()
        self.close_connection = True
        self.wfile.write(body)

    def handle_arm_action(self):
        reject = lambda code, msg: self.respond_json(code, {'ok': False, 'execution': 'rejected', 'error': msg})
        provided = self.headers.get('Authorization', '')
        if len(self.server.gripper_token) < 16 or not hmac.compare_digest(provided.encode(), ('Bearer ' + self.server.gripper_token).encode()):
            reject(403, '控制未授权')
            return
        origin = self.headers.get('Origin')
        if (self.headers.get_content_type() != 'application/json' or self.headers.get('Transfer-Encoding') or
                (origin and urlsplit(origin).netloc != self.headers.get('Host'))):
            reject(403, '无效请求')
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 0 < length <= 256:
                raise ValueError()
            self.connection.settimeout(5)
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict):
                raise ValueError()
            if self.path == '/api/arm-collision':
                valid = set(data) == {'enabled'} and type(data.get('enabled')) is bool
            elif self.path == '/api/arm-control':
                schemas = {'open': {'op'}, 'heartbeat': {'op', 'session', 'nonce'}, 'close': {'op', 'session'}}
                schemas['save_pose'] = {'op', 'session', 'label'}
                schemas['jog'] = {'op', 'session', 'sequence', 'ticket', 'attitude', 'axes'}
                schemas['jog_end'] = {'op', 'session', 'sequence'}
                valid = isinstance(data.get('op'), str) and set(data) == schemas.get(data['op'])
                if valid and data['op'] == 'save_pose':
                    valid = isinstance(data['label'], str) and 0 < len(data['label'].strip()) <= 24
            else:
                fields = {'name', 'session', 'sequence'}
                valid = (isinstance(data.get('name'), str) and isinstance(data.get('session'), str)
                         and type(data.get('sequence')) is int and data['sequence'] > 0)
                if valid and data['name'] == 'gravity':
                    valid = set(data) == fields | {'enabled'} and type(data['enabled']) is bool
                elif valid and data['name'] == 'stop':
                    valid = set(data) == fields
                elif valid:
                    valid = set(data) in (fields, fields | {'speed'})
                    if 'speed' in data:
                        v = data['speed']
                        valid = valid and type(v) in (int, float) and v in (0.3, 0.45, 0.6)
            if not valid:
                raise ValueError()
        except (OSError, ValueError, TypeError):
            reject(400, '无效动作请求')
            return
        try:
            short = self.path in ('/api/arm-control', '/api/arm-collision') or data.get('name') == 'stop'
            code, result = self._upstream_gripper('POST', data, path=self.path, timeout=2 if short else 305)
            self.respond_json(code, result)
        except (OSError, ValueError, http.client.HTTPException):
            self.respond_json(503, {'ok': False, 'execution': 'unknown', 'error': '动作结果未知，请查看机械臂状态'})

    def arm_broker(self, method, body=None, restart=False):
        class UnixHTTP(http.client.HTTPConnection):
            def connect(inner):
                inner.sock = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
                inner.sock.settimeout(35 if restart else 5)
                inner.sock.connect(str(self.server.arm_socket))
        if self.server.arm_socket is None:
            raise OSError('startup broker unavailable')
        conn = UnixHTTP('localhost', timeout=35 if restart else 5)
        try:
            payload = json.dumps(body).encode() if body is not None else None
            conn.request(method, ('/restart' if restart else '/start') if method == 'POST' else '/status', body=payload,
                         headers={'Content-Type': 'application/json', 'Connection': 'close'})
            response = conn.getresponse()
            raw = response.read(MAX_JSON + 1)
            if len(raw) > MAX_JSON:
                raise ValueError('response too large')
            data = json.loads(raw)
            if not isinstance(data, dict):
                raise ValueError('invalid response')
            return response.status, data
        finally:
            conn.close()

    def handle_arm_start(self):
        reject = lambda code, msg: self.respond_json(code, {'ok': False, 'execution': 'rejected', 'error': msg})
        provided = self.headers.get('Authorization', '')
        if not self.server.gripper_available or not hmac.compare_digest(provided.encode(), ('Bearer ' + self.server.gripper_token).encode()):
            reject(403, '控制未授权')
            return
        origin = self.headers.get('Origin')
        if (self.headers.get_content_type() != 'application/json' or self.headers.get('Transfer-Encoding') or
                (origin and urlsplit(origin).netloc != self.headers.get('Host'))):
            reject(403, '无效请求')
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 0 < length <= 256:
                raise ValueError()
            self.connection.settimeout(5)
            data = json.loads(self.rfile.read(length))
            if not isinstance(data, dict) or set(data) != {'confirm'} or data['confirm'] is not True:
                raise ValueError()
        except (OSError, ValueError, TypeError):
            reject(400, '无效请求')
            return
        try:
            code, data = self.arm_broker('POST', {'confirm': True}, restart=self.path == '/api/arm-restart')
            self.respond_json(code, data)
        except (OSError, ValueError, http.client.HTTPException):
            self.respond_json(503, {'ok': False, 'execution': 'unknown', 'error': '启动结果未知，请检查服务状态'})

    def handle_gripper(self):
        reject = lambda code, reason: self.respond_json(code, {'ok': False, 'execution': 'rejected', 'error': reason})
        token = self.server.gripper_token
        provided = self.headers.get('Authorization', '')
        if not self.server.gripper_available or not hmac.compare_digest(provided.encode(), ('Bearer ' + token).encode()):
            reject(403, '控制未授权或未配置')
            return
        origin = self.headers.get('Origin')
        if (self.headers.get_content_type() != 'application/json' or self.headers.get('Transfer-Encoding') or
                (origin and urlsplit(origin).netloc != self.headers.get('Host'))):
            reject(403, '无效请求')
            return
        try:
            length = int(self.headers.get('Content-Length', '0'))
            if not 0 < length <= 256:
                raise ValueError('invalid length')
            self.connection.settimeout(5)
            data = json.loads(self.rfile.read(length))
            if self.path == '/api/gripper':
                valid = isinstance(data, dict) and set(data) == {'action'} and data['action'] in ('open', 'close')
            else:
                valid = isinstance(data, dict) and set(data) == {'confirm'} and data['confirm'] is True
            if not valid:
                raise ValueError('invalid request')
        except (ValueError, TypeError, OSError):
            reject(400, '无效请求')
            return
        if not self.server.gripper_lock.acquire(blocking=False):
            reject(409, '夹爪操作进行中')
            return
        try:
            self._gripper_locked(data, reject)
        finally:
            self.server.gripper_lock.release()

    def _upstream_gripper(self, method, data=None, *, path='/api/gripper', timeout=5):
        upstream = http.client.HTTPConnection('127.0.0.1', self.server.upstream_port, timeout=timeout)
        try:
            body = json.dumps(data, separators=(',', ':')).encode() if data is not None else None
            headers = {'Connection': 'close'}
            if body is not None:
                headers.update({'Content-Type': 'application/json',
                                'Origin': f'http://127.0.0.1:{self.server.upstream_port}'})
            upstream.request(method, path, body=body, headers=headers)
            response = upstream.getresponse()
            raw = response.read(MAX_JSON + 1)
            if len(raw) > MAX_JSON:
                raise ValueError('response too large')
            result = json.loads(raw)
            if not isinstance(result, dict):
                raise ValueError('invalid response')
            return response.status, result
        finally:
            upstream.close()

    def _gripper_locked(self, data, reject):
        state = self.server.gripper_state_file
        if self.path.endswith('/recheck'):
            try:
                code, status = self._upstream_gripper('GET')
                measured, target = status.get('measured'), status.get('target')
                finite = lambda x: isinstance(x, (int, float)) and not isinstance(x, bool) and math.isfinite(x) and 0 <= x <= 1
                if (code != 200 or status.get('connected') is not True or status.get('ready') is not True or
                        status.get('feedback_fresh') is not True or not finite(measured) or not finite(target)):
                    reject(503, '尚未取得可用的夹爪反馈')
                    return
                state.unlink(missing_ok=True)
                self.respond_json(200, {'ok': True, 'checked': True, 'status': status})
            except (OSError, ValueError, http.client.HTTPException):
                reject(503, '夹爪状态复核失败')
            return
        if state.exists():
            reject(409, '上次命令结果未知，请先复核')
            return
        try:
            state.parent.mkdir(mode=0o700, parents=True, exist_ok=True)
            fd = os.open(state, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
            with os.fdopen(fd, 'wb') as marker:
                marker.write(b'gripper command pending or uncertain\n')
                marker.flush()
                os.fsync(marker.fileno())
            dir_fd = os.open(state.parent, os.O_RDONLY | os.O_DIRECTORY)
            try:
                os.fsync(dir_fd)
            finally:
                os.close(dir_fd)
        except OSError:
            reject(503, '无法记录夹爪命令状态')
            return
        try:
            code, result = self._upstream_gripper('POST', data)
            expected = 1.0 if data['action'] == 'open' else 0.0
            if code == 200 and result.get('ok') is True and result.get('accepted') is True and result.get('target') == expected:
                state.unlink()
                self.respond_json(200, {'ok': True, 'accepted': True, 'target': expected})
                return
            if 400 <= code < 600 and result.get('ok') is False and result.get('execution') == 'rejected':
                # The controller explicitly did not accept this command.
                # Preserve that evidence instead of forcing an uncertainty recheck.
                state.unlink()
                reject(code, result.get('error') or '夹爪命令未执行')
                return
        except (OSError, ValueError, http.client.HTTPException):
            pass
        self.respond_json(503, {'ok': False, 'execution': 'unknown', 'error': '命令结果未知，请检查夹爪状态'})

    def do_GET(self):
        if self.path == '/api/arm-startup':
            try:
                code, data = self.arm_broker('GET')
                self.respond_json(code, data)
            except (OSError, ValueError, http.client.HTTPException):
                self.respond_json(503, {'ok': False})
            return
        if self.path not in ALLOWED:
            self.send_error(404)
            return
        upstream = http.client.HTTPConnection('127.0.0.1', self.server.upstream_port, timeout=5)
        response = None
        try:
            if self.path == '/stream.mjpg':
                upstream.connect()
                upstream.sock.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 32768)
            upstream.request('GET', self.path, headers={'Connection': 'close'})
            response = upstream.getresponse()
            if response.status != 200:
                self.send_error(502)
                return
            is_stream = self.path == '/stream.mjpg'
            if not is_stream:
                body = response.read(MAX_JSON + 1)
                if len(body) > MAX_JSON:
                    self.send_error(502)
                    return
                if self.path in ('/api/gripper', '/api/arm-actions'):
                    try:
                        status = json.loads(body)
                        if not isinstance(status, dict): raise ValueError('invalid status')
                        status['control_available'] = (self.server.gripper_available if self.path == '/api/gripper'
                                                       else len(self.server.gripper_token) >= 16)
                        if self.path == '/api/gripper':
                            status['control_uncertain'] = self.server.gripper_uncertain()
                        body = json.dumps(status, ensure_ascii=False, allow_nan=False).encode('utf-8')
                    except (ValueError, TypeError):
                        self.send_error(502)
                        return
            self.send_response(200)
            self.send_header('Content-Type', response.getheader('Content-Type', 'application/octet-stream'))
            self.send_header('Cache-Control', 'no-store')
            self.send_header('Connection', 'close')
            if not is_stream:
                self.send_header('Content-Length', str(len(body)))
            self.end_headers()
            self.close_connection = True
            if not is_stream:
                self.wfile.write(body)
            else:
                # A disconnected or slow viewer must not accumulate seconds of
                # video in kernel buffers or keep the upstream stream alive.
                self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 32768)
                self.connection.settimeout(2)
                while True:
                    chunk = response.read1(16384)
                    if not chunk:
                        break
                    self.wfile.write(chunk)
                    self.wfile.flush()
        except (OSError, http.client.HTTPException, socket.timeout):
            # The client or source may disappear during streaming. Never retry
            # or reinterpret an in-flight request as an actuator operation.
            self.close_connection = True
        finally:
            if response is not None:
                response.close()
            upstream.close()

    def log_message(self, format, *args):
        pass


class RelayServer(ThreadingHTTPServer):
    daemon_threads = True
    allow_reuse_address = True

    def __init__(self, address, upstream_port, gripper_token='', gripper_state_file=None, arm_socket=None):
        self.upstream_port = upstream_port
        self.gripper_token = gripper_token
        self.gripper_state_file = Path(gripper_state_file) if gripper_state_file else None
        self.gripper_available = len(gripper_token) >= 16 and self.gripper_state_file is not None
        self.gripper_lock = threading.Lock()
        self.arm_socket = Path(arm_socket) if arm_socket else None
        super().__init__(address, RelayHandler)

    def gripper_uncertain(self):
        return self.gripper_state_file is not None and self.gripper_state_file.exists()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument('--bind', required=True)
    parser.add_argument('--port', type=int, default=8765)
    parser.add_argument('--upstream-port', type=int, default=8765)
    parser.add_argument('--gripper-state-file')
    parser.add_argument('--arm-socket')
    args = parser.parse_args()
    RelayServer((args.bind, args.port), args.upstream_port,
                os.environ.get('DUOJIN_REMOTE_TOKEN', ''), args.gripper_state_file, args.arm_socket).serve_forever()


if __name__ == '__main__':
    main()
