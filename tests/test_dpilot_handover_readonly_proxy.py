import http.client
import importlib.util
import pathlib
import socket
import tempfile
import threading
import unittest
from unittest.mock import patch
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

spec = importlib.util.spec_from_file_location('relay', pathlib.Path(__file__).resolve().parents[1] / 'scripts/dpilot_handover_readonly_proxy.py')
relay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(relay)

class Source(BaseHTTPRequestHandler):
    calls = []
    def do_POST(self):
        body = self.rfile.read(int(self.headers['Content-Length']))
        self.calls.append((self.path, body))
        self.send_response(200)
        self.send_header('Content-Length', '11')
        self.end_headers()
        self.wfile.write(b'{"ok":true}')
    def do_GET(self):
        self.calls.append(self.path)
        body = b'--frame\r\nContent-Type: image/jpeg\r\n\r\nframe\r\n' if self.path == '/stream.mjpg' else b'{"state":"running"}'
        self.send_response(200)
        self.send_header('Content-Type', 'multipart/x-mixed-replace; boundary=frame' if self.path == '/stream.mjpg' else 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)
    def log_message(self, *args): pass

class RelayTest(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.source = ThreadingHTTPServer(('127.0.0.1', 0), Source)
        cls.proxy = relay.RelayServer(('127.0.0.1', 0), cls.source.server_port)
        for server in (cls.source, cls.proxy):
            threading.Thread(target=server.serve_forever, daemon=True).start()
    @classmethod
    def tearDownClass(cls):
        for server in (cls.proxy, cls.source): server.shutdown(); server.server_close()
    def request(self, method, path, body=None, headers=None):
        c = http.client.HTTPConnection('127.0.0.1', self.proxy.server_port, timeout=2)
        c.request(method, path, body=body, headers=headers or {})
        r = c.getresponse(); result = (r.status, r.getheader('Content-Type'), r.read()); c.close(); return result
    def test_readonly_allowlist(self):
        Source.calls.clear()
        for path in ('/api/status', '/api/gripper'):
            status, typ, body = self.request('GET', path)
            self.assertEqual(status, 200); self.assertEqual(typ, 'application/json'); self.assertIn(b'running', body)
        status, typ, body = self.request('GET', '/stream.mjpg')
        self.assertEqual(status, 200); self.assertIn('multipart/', typ); self.assertIn(b'frame', body)
        self.assertEqual(self.request('GET', '/')[0], 404)
        self.assertEqual(self.request('GET', '/api/status?x=1')[0], 404)
        self.assertEqual(self.request('POST', '/api/gripper')[0], 403)
        self.assertEqual(Source.calls, ['/api/status', '/api/gripper', '/stream.mjpg'])

    def test_camera_controls_forward_only_complete_linked_settings(self):
        headers = {'Content-Type': 'application/json'}
        valid = '{"camera":{"group":"exposure","auto":false,"exposure":6000,"gain":16}}'
        self.assertEqual(self.request('POST', '/api/vision', valid, headers)[0], 200)
        self.assertEqual(Source.calls[-1], ('/api/vision', valid.encode()))
        for body in ('{"camera":{"group":"exposure","auto":1}}',
                     '{"camera":{"group":"exposure","auto":false,"gain":16}}',
                     '{"camera":{"group":"white_balance","auto":true,"gain":1}}'):
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 400)

    def test_only_view_selection_is_forwarded(self):
        Source.calls.clear()
        headers = {'Content-Type': 'application/json'}
        for view in ('overview', 'stitch', 'left', 'right'):
            self.assertEqual(self.request('POST', '/api/vision', '{"view":"' + view + '"}', headers)[0], 200)
        for body in ('{}', '{"view":"left","show_hands":false}', '{"view":"bad"}', '[]', 'x'):
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 400)
        self.assertEqual(self.request('POST', '/api/vision', '{"view":"left"}', {'Content-Type': 'text/plain'})[0], 403)
        self.assertEqual(self.request('POST', '/api/vision', '{"view":"left"}', {**headers, 'Origin': 'http://other.example'})[0], 403)
        self.assertEqual(self.request('POST', '/api/gripper', '{"action":"open"}', headers)[0], 403)
        self.assertEqual([entry[0] for entry in Source.calls], ['/api/vision'] * 4)

    def test_only_supported_models_are_forwarded(self):
        Source.calls.clear()
        headers = {'Content-Type': 'application/json'}
        for model in ('efficienttam', 'mobile-sam', 'sam-vit-b'):
            self.assertEqual(self.request('POST', '/api/vision', '{"segmenter":"' + model + '"}', headers)[0], 200)
        for body in ('{"segmenter":"edgetam"}', '{"segmenter":"mobile-sam","view":"left"}', '{"action":"open"}'):
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 400)
        self.assertEqual([entry[0] for entry in Source.calls], ['/api/vision'] * 3)

    def test_detection_override_forwards_only_boolean(self):
        Source.calls.clear()
        headers = {'Content-Type': 'application/json'}
        for body in ('{"detect_when_open":true}', '{"detect_when_open":false}'):
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 200)
        for body in ('{"detect_when_open":1}', '{"detect_when_open":"false"}',
                     '{"detect_when_open":null}', '{"detect_when_open":true,"action":"open"}'):
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 400)
        self.assertEqual([entry[0] for entry in Source.calls], ['/api/vision'] * 2)

    def test_auto_release_requires_control_token_and_a_boolean(self):
        Source.calls.clear()
        headers = {'Content-Type': 'application/json'}
        with patch.object(self.proxy, 'gripper_token', 'unit-test-authorization'):
            body = '{"auto_release_enabled":true}'
            self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 403)
            headers['Authorization'] = 'Bearer unit-test-authorization'
            for value in ('true', 'false'):
                body = '{"auto_release_enabled":' + value + '}'
                self.assertEqual(self.request('POST', '/api/vision', body, headers)[0], 200)
            self.assertEqual(self.request('POST', '/api/vision', '{"auto_release_enabled":1}', headers)[0], 400)
        self.assertEqual(len(Source.calls), 2)

    def test_display_controls_forward_only_booleans(self):
        headers = {'Content-Type': 'application/json'}
        Source.calls.clear()
        for key in ('show_edges', 'show_hands', 'show_masks'):
            for value in ('true', 'false'):
                self.assertEqual(self.request('POST', '/api/vision', '{"' + key + '":' + value + '}', headers)[0], 200)
            for value in ('1', 'null', '"true"'):
                self.assertEqual(self.request('POST', '/api/vision', '{"' + key + '":' + value + '}', headers)[0], 400)
        self.assertEqual(len(Source.calls), 6)

    def test_preview_rate_only_allows_supported_integer_values(self):
        headers = {'Content-Type': 'application/json'}
        for value in ('2', '5', '10'):
            self.assertEqual(self.request('POST', '/api/vision', '{"preview_fps":' + value + '}', headers)[0], 200)
        for value in ('true', '2.0', '0', '30', '"5"'):
            self.assertEqual(self.request('POST', '/api/vision', '{"preview_fps":' + value + '}', headers)[0], 400)

    def test_slow_stream_client_is_disconnected(self):
        finished = threading.Event()
        class BusySource(BaseHTTPRequestHandler):
            def do_GET(self):
                self.send_response(200)
                self.send_header('Content-Type', 'multipart/x-mixed-replace; boundary=frame')
                self.end_headers()
                try:
                    while True:
                        self.wfile.write(b'x' * 16384)
                except OSError:
                    pass
            def log_message(self, *args): pass
        class TrackedRelay(relay.RelayHandler):
            def do_GET(self):
                try: super().do_GET()
                finally: finished.set()
        source = ThreadingHTTPServer(('127.0.0.1', 0), BusySource)
        proxy = ThreadingHTTPServer(('127.0.0.1', 0), TrackedRelay)
        proxy.upstream_port = source.server_port
        for server in (source, proxy):
            threading.Thread(target=server.serve_forever, daemon=True).start()
        client = socket.socket()
        client.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        try:
            client.connect(('127.0.0.1', proxy.server_port))
            client.sendall(b'GET /stream.mjpg HTTP/1.1\r\nHost: localhost\r\n\r\n')
            self.assertTrue(finished.wait(8), 'slow stream was not closed')
        finally:
            client.close()
            for server in (proxy, source): server.shutdown(); server.server_close()

if __name__ == '__main__': unittest.main()
