import http.client
import importlib.util
import json
from pathlib import Path
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer

spec = importlib.util.spec_from_file_location('relay', Path(__file__).resolve().parents[1] / 'scripts/dpilot_handover_readonly_proxy.py')
relay = importlib.util.module_from_spec(spec)
spec.loader.exec_module(relay)


class FakeVision(BaseHTTPRequestHandler):
    calls = []
    ready = True
    drop = False
    failure = None

    def do_GET(self):
        self.calls.append(('GET', self.path))
        self.reply({'connected': True, 'ready': self.ready, 'feedback_fresh': self.ready,
                    'target': 0.5, 'measured': 0.4})

    def do_POST(self):
        body = json.loads(self.rfile.read(int(self.headers['Content-Length'])))
        self.calls.append(('POST', self.path, body))
        if self.drop:
            self.close_connection = True
            return
        if self.failure is not None:
            self.reply(self.failure, 409)
            return
        self.reply({'ok': True, 'accepted': True, 'target': 1.0 if body['action'] == 'open' else 0.0})

    def reply(self, value, code=200):
        body = json.dumps(value).encode()
        self.send_response(code)
        self.send_header('Content-Type', 'application/json')
        self.send_header('Content-Length', str(len(body)))
        self.end_headers()
        self.wfile.write(body)

    def log_message(self, *args): pass


class GripperRelayTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.state = Path(self.temp.name) / 'state'
        FakeVision.calls = []
        FakeVision.ready = True
        FakeVision.drop = False
        FakeVision.failure = None
        self.source = ThreadingHTTPServer(('127.0.0.1', 0), FakeVision)
        self.proxy = relay.RelayServer(('127.0.0.1', 0), self.source.server_port,
                                       'test-control-token-123', self.state)
        for server in (self.source, self.proxy):
            threading.Thread(target=server.serve_forever, daemon=True).start()

    def tearDown(self):
        for server in (self.proxy, self.source):
            server.shutdown(); server.server_close()
        self.temp.cleanup()

    def request(self, method, path, data=None, token='test-control-token-123'):
        conn = http.client.HTTPConnection('127.0.0.1', self.proxy.server_port, timeout=6)
        headers = {'Content-Type': 'application/json', 'Authorization': 'Bearer ' + token}
        conn.request(method, path, None if data is None else json.dumps(data), headers)
        response = conn.getresponse()
        result = response.status, json.loads(response.read())
        conn.close()
        return result

    def test_authenticated_actions_and_unauthorized_rejected(self):
        self.assertEqual(self.request('POST', '/api/gripper', {'action': 'open'}, 'bad')[0], 403)
        self.assertEqual(self.request('POST', '/api/gripper', {'action': 'dance'})[0], 400)
        self.assertEqual(FakeVision.calls, [])
        code, result = self.request('POST', '/api/gripper', {'action': 'open'})
        self.assertEqual(code, 200)
        self.assertTrue(result['accepted'])
        self.assertEqual(result['target'], 1.0)
        self.assertEqual(FakeVision.calls, [('POST', '/api/gripper', {'action': 'open'})])
        self.assertFalse(self.state.exists())
        code, result = self.request('POST', '/api/gripper', {'action': 'close'})
        self.assertEqual((code, result['target']), (200, 0.0))

    def test_lost_reply_latches_across_relay_restart_until_explicit_fresh_recheck(self):
        FakeVision.drop = True
        code, result = self.request('POST', '/api/gripper', {'action': 'close'})
        self.assertEqual(code, 503)
        self.assertEqual(result['execution'], 'unknown')
        self.assertTrue(self.state.exists())
        self.assertEqual(self.request('POST', '/api/gripper', {'action': 'open'})[0], 409)
        self.assertEqual(len([v for v in FakeVision.calls if v[0] == 'POST']), 1)
        self.proxy.shutdown(); self.proxy.server_close()
        self.proxy = relay.RelayServer(('127.0.0.1', 0), self.source.server_port,
                                       'test-control-token-123', self.state)
        threading.Thread(target=self.proxy.serve_forever, daemon=True).start()
        self.assertTrue(self.request('GET', '/api/gripper')[1]['control_uncertain'])
        self.assertEqual(self.request('POST', '/api/gripper/recheck', {'confirm': 1})[0], 400)
        self.assertTrue(self.state.exists())
        FakeVision.ready = False
        self.assertEqual(self.request('POST', '/api/gripper/recheck', {'confirm': True})[0], 503)
        self.assertTrue(self.state.exists())
        FakeVision.ready = True
        self.assertEqual(self.request('POST', '/api/gripper/recheck', {'confirm': True})[0], 200)
        self.assertFalse(self.state.exists())
        FakeVision.drop = False
        self.assertEqual(self.request('POST', '/api/gripper', {'action': 'open'})[0], 200)

    def test_explicit_upstream_rejection_does_not_require_recheck(self):
        FakeVision.failure = {'ok': False, 'execution': 'rejected', 'error': 'controller busy'}
        code, result = self.request('POST', '/api/gripper', {'action': 'close'})
        self.assertEqual(code, 409)
        self.assertEqual(result['execution'], 'rejected')
        self.assertFalse(self.state.exists())
        FakeVision.failure = None
        self.assertEqual(self.request('POST', '/api/gripper', {'action': 'open'})[0], 200)

    def test_unclassified_upstream_error_still_has_unknown_execution(self):
        FakeVision.failure = {'ok': False, 'error': 'legacy error'}
        code, result = self.request('POST', '/api/gripper', {'action': 'close'})
        self.assertEqual(code, 503)
        self.assertEqual(result['execution'], 'unknown')
        self.assertTrue(self.state.exists())


if __name__ == '__main__': unittest.main()
