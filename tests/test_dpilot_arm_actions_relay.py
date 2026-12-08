import http.client
from contextlib import closing
import importlib.util
import json
from pathlib import Path
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

spec = importlib.util.spec_from_file_location('relay', Path(__file__).resolve().parents[1] / 'scripts/dpilot_handover_readonly_proxy.py')
relay = importlib.util.module_from_spec(spec); spec.loader.exec_module(relay)


class Source(BaseHTTPRequestHandler):
    calls = []
    drop = False
    def do_GET(self):
        self.respond({'connected': True, 'ready': True, 'busy': False, 'actions': [{'name': 'home', 'session': 'session-1', 'sequence': 1}]})
    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.calls.append((self.path, body))
        if self.drop:
            self.close_connection = True
            return
        self.respond({'ok': True, 'accepted': True, **body, 'command_submission_complete': True})
    def respond(self, data):
        body = json.dumps(data).encode()
        self.send_response(200); self.send_header('Content-Length', str(len(body)))
        self.end_headers(); self.wfile.write(body)
    def log_message(self, *args): pass


class ArmRelayTests(unittest.TestCase):
    def setUp(self):
        Source.calls = []; Source.drop = False
        self.source = ThreadingHTTPServer(('127.0.0.1', 0), Source)
        self.proxy = relay.RelayServer(('127.0.0.1', 0), self.source.server_port, 'test-control-token-123')
        for server in (self.source, self.proxy):
            threading.Thread(target=server.serve_forever, daemon=True).start()
    def tearDown(self):
        for server in (self.proxy, self.source):
            server.shutdown(); server.server_close()
    def request(self, method, data=None, token='test-control-token-123', path='/api/arm-actions'):
        with closing(http.client.HTTPConnection('127.0.0.1', self.proxy.server_port, timeout=3)) as conn:
            conn.request(method, path, json.dumps(data) if data is not None else None,
                         {'Content-Type': 'application/json', 'Authorization': 'Bearer ' + token})
            response = conn.getresponse()
            return response.status, json.loads(response.read())
    def test_only_named_authorized_requests_are_forwarded(self):
        self.assertTrue(self.request('GET')[1]['control_available'])
        self.assertEqual(self.request('POST', {'name': 'home', 'session': 'session-1', 'sequence': 1}, 'wrong')[0], 403)
        self.assertEqual(self.request('POST', {'name': 'home', 'speed': 10})[0], 400)
        self.assertEqual(Source.calls, [])
        self.assertEqual(self.request('POST', {'name': 'home', 'session': 'session-1', 'sequence': 1})[0], 200)
        self.assertEqual(self.request('POST', {'name': 'gravity', 'enabled': True, 'session': 'session-1', 'sequence': 2})[0], 200)
        self.assertEqual(Source.calls, [('/api/arm-actions', {'name': 'home', 'session': 'session-1', 'sequence': 1}),
                                       ('/api/arm-actions', {'name': 'gravity', 'enabled': True, 'session': 'session-1', 'sequence': 2})])
    def test_speed_is_forwarded_only_for_configured_safe_values(self):
        for value in (0.3, 0.45, 0.6):
            payload = {'name': 'zero', 'session': 'session-1', 'sequence': 1, 'speed': value}
            self.assertEqual(self.request('POST', payload)[0], 200)
            self.assertEqual(Source.calls[-1][1], payload)
        for value in (True, 0.7, -1, '0.6', None):
            payload = {'name': 'zero', 'session': 'session-1', 'sequence': 2, 'speed': value}
            self.assertEqual(self.request('POST', payload)[0], 400)
        self.assertEqual(len(Source.calls), 3)
        self.assertEqual(self.request('POST', {'name': 'stop', 'session': 'session-1', 'sequence': 2, 'speed': 0.3})[0], 400)

    def test_control_messages_require_auth_and_preserve_nonce(self):
        data = {'op': 'heartbeat', 'session': 'session-1', 'nonce': 'nonce-1'}
        self.assertEqual(self.request('POST', data, 'wrong', '/api/arm-control')[0], 403)
        self.assertEqual(Source.calls, [])
        self.assertEqual(self.request('POST', data, path='/api/arm-control')[0], 200)
        self.assertEqual(Source.calls, [('/api/arm-control', data)])

    def test_collision_switch_is_authenticated_and_boolean_only(self):
        self.assertEqual(self.request('POST', {'enabled': True}, 'wrong', '/api/arm-collision')[0], 403)
        self.assertEqual(self.request('POST', {'enabled': 1}, path='/api/arm-collision')[0], 400)
        self.assertEqual(Source.calls, [])
        for value in (True, False):
            code, result = self.request('POST', {'enabled': value}, path='/api/arm-collision')
            self.assertEqual(code, 200)
            self.assertEqual(result['enabled'], value)
        self.assertEqual(Source.calls, [('/api/arm-collision', {'enabled': True}),
                                       ('/api/arm-collision', {'enabled': False})])

    def test_lost_response_does_not_repeat_action_or_add_recheck_lock(self):
        Source.drop = True
        self.assertEqual(self.request('POST', {'name': 'home', 'session': 'session-1', 'sequence': 1})[1]['execution'], 'unknown')
        self.assertEqual(len(Source.calls), 1)
        Source.drop = False
        self.assertEqual(self.request('POST', {'name': 'home', 'session': 'session-1', 'sequence': 1})[0], 200)
        self.assertEqual(len(Source.calls), 2)


if __name__ == '__main__': unittest.main()
