import http.client
import importlib.util
import json
from pathlib import Path
import tempfile
import threading
import unittest
from unittest.mock import patch

root = Path(__file__).resolve().parents[1]
def load(name, path):
    spec = importlib.util.spec_from_file_location(name, root / path)
    module = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(module)
    return module

broker = load('arm_broker', 'scripts/dpilot_a1z_start_broker.py')
relay = load('arm_relay', 'scripts/dpilot_handover_readonly_proxy.py')

class StartTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.socket = str(Path(self.temp.name) / 'control.sock')
        self.broker = broker.Server(self.socket)
        self.relay = relay.RelayServer(('127.0.0.1', 0), 1, 'test-control-token-123', Path(self.temp.name) / 'state', self.socket)
        for s in (self.broker, self.relay):
            threading.Thread(target=s.serve_forever, daemon=True).start()
    def tearDown(self):
        for s in (self.relay, self.broker):
            s.shutdown(); s.server_close()
        self.temp.cleanup()
    def request(self, method='GET', body=None, token='test-control-token-123', path='/api/arm-startup'):
        c = http.client.HTTPConnection('127.0.0.1', self.relay.server_port, timeout=5)
        c.request(method, path, None if body is None else json.dumps(body),
                  {'Content-Type':'application/json', 'Authorization':'Bearer ' + token})
        r = c.getresponse(); result = r.status, json.loads(r.read()); c.close(); return result
    @patch.object(broker.subprocess, 'run')
    @patch.object(broker, 'service_state', return_value='inactive')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_detect_does_not_start_and_click_starts_once(self, _count, _state, run):
        self.assertTrue(self.request()[1]['can_start'])
        run.assert_not_called()
        self.assertEqual(self.request('POST', {'confirm': True}, 'wrong')[0], 403)
        self.assertEqual(self.request('POST', {'confirm': 1})[0], 400)
        run.assert_not_called()
        self.assertTrue(self.request('POST', {'confirm': True})[1]['accepted'])
        run.assert_called_once_with(['/usr/bin/sudo', '-n', '/usr/bin/systemctl', 'start', '--no-block', broker.SERVICE],
                                    capture_output=True, timeout=5, check=True)
        self.assertFalse(self.request()[1]['can_start'])
        self.assertEqual(self.request('POST', {'confirm': True})[0], 409)
    @patch.object(broker.subprocess, 'run')
    @patch.object(broker, 'service_state', return_value='inactive')
    @patch.object(broker, 'adapter_count', return_value=0)
    def test_absent_adapter_fails_closed(self, _count, _state, run):
        self.assertFalse(self.request()[1]['can_start'])
        self.assertEqual(self.request('POST', {'confirm': True})[0], 409)
        run.assert_not_called()
    @patch.object(broker.subprocess, 'run', side_effect=TimeoutError())
    @patch.object(broker, 'service_state', return_value='inactive')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_unknown_result_is_not_retried(self, _count, _state, run):
        self.assertEqual(self.request('POST', {'confirm': True})[1]['execution'], 'unknown')
        self.assertEqual(self.request('POST', {'confirm': True})[0], 409)
        run.assert_called_once()

    @patch.object(broker.time, 'monotonic')
    @patch.object(broker.subprocess, 'run')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_failure_notice_then_reset_requires_another_manual_start(self, _count, run, now):
        state = {'value': 'failed'}
        def reset(*_args, **_kwargs):
            state['value'] = 'inactive'
        run.side_effect = reset
        with patch.object(broker, 'service_state', side_effect=lambda: state['value']):
            now.return_value = 100
            self.assertEqual(self.request()[1]['service_state'], 'failed')
            now.return_value = 104.9
            self.assertFalse(self.request()[1]['can_start'])
            run.assert_not_called()
            now.return_value = 105
            result = self.request()[1]
            self.assertEqual(result['service_state'], 'inactive')
            self.assertTrue(result['can_start'])
            run.assert_called_once_with(['/usr/bin/sudo', '-n', '/usr/bin/systemctl', 'reset-failed', broker.SERVICE],
                                        capture_output=True, timeout=5, check=True)
            self.assertTrue(self.request('POST', {'confirm': True})[1]['accepted'])
            self.assertEqual(run.call_count, 2)

    @patch.object(broker.time, 'monotonic')
    @patch.object(broker.subprocess, 'run', side_effect=OSError('reset failed'))
    @patch.object(broker, 'service_state', return_value='failed')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_reset_error_stays_failed_and_is_not_retried_immediately(self, _count, _state, run, now):
        now.return_value = 100
        self.request()
        now.return_value = 105
        self.assertFalse(self.request()[1]['can_start'])
        self.assertFalse(self.request()[1]['can_start'])
        run.assert_called_once()

    @patch.object(broker.subprocess, 'run')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_restart_requires_confirmation_and_stops_before_start(self, _count, run):
        state = {'value': 'active'}
        def execute(args, **_kwargs):
            if 'stop' in args: state['value'] = 'inactive'
        run.side_effect = execute
        with patch.object(broker, 'service_state', side_effect=lambda: state['value']):
            path = '/api/arm-restart'
            self.assertEqual(self.request('POST', {'confirm': True}, 'wrong', path)[0], 403)
            self.assertEqual(self.request('POST', {'confirm': False}, path=path)[0], 400)
            run.assert_not_called()
            self.assertTrue(self.request('POST', {'confirm': True}, path=path)[1]['accepted'])
            self.assertEqual([call.args[0][3] for call in run.call_args_list], ['stop', 'start'])
            self.assertEqual(self.request('POST', {'confirm': True}, path=path)[0], 409)
            self.assertEqual(run.call_count, 2)

    @patch.object(broker.subprocess, 'run', side_effect=TimeoutError())
    @patch.object(broker, 'service_state', return_value='active')
    @patch.object(broker, 'adapter_count', return_value=1)
    def test_failed_stop_never_starts(self, _count, _state, run):
        code, data = self.request('POST', {'confirm': True}, path='/api/arm-restart')
        self.assertEqual(code, 503)
        self.assertEqual(data['execution'], 'stop_unknown')
        self.assertEqual(run.call_count, 1)
        self.assertIn('stop', run.call_args.args[0])

    @patch.object(broker.subprocess, 'run')
    @patch.object(broker, 'service_state', side_effect=['active', 'inactive'])
    @patch.object(broker, 'adapter_count', side_effect=[1, 0])
    def test_adapter_disappearing_during_stop_prevents_start(self, _count, _state, run):
        code, data = self.request('POST', {'confirm': True}, path='/api/arm-restart')
        self.assertEqual(code, 409)
        self.assertEqual(data['execution'], 'stopped_only')
        self.assertEqual(run.call_count, 1)

if __name__ == '__main__': unittest.main()
