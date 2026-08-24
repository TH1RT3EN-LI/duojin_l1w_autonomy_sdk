import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.action_adapters import JsonlHandoffDogAdapter, create_action_adapter
from m260c_voice_agent.action_fsm import ActionIntent
from m260c_voice_agent.mock_dog import MockDogAdapter


class ActionAdaptersTest(unittest.TestCase):
    def test_default_adapter_is_mock(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            adapter, info = create_action_adapter({}, tmpdir)

        self.assertIsInstance(adapter, MockDogAdapter)
        self.assertEqual(info.adapter_type, "mock")
        self.assertIn("mock adapter active", info.robot_state)

    def test_jsonl_handoff_adapter_writes_confirmed_intent(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = Path(tmpdir) / "actions.jsonl"
            adapter = JsonlHandoffDogAdapter(path)

            result = adapter.execute(ActionIntent("move_forward", {"duration_s": 1.0}))

            self.assertTrue(result.accepted)
            self.assertEqual(result.status, "queued_to_jsonl_handoff")
            rows = path.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(rows), 1)
            event = json.loads(rows[0])
            self.assertEqual(event["status"], "queued")
            self.assertEqual(event["intent"]["name"], "move_forward")
            self.assertEqual(event["intent"]["parameters"], {"duration_s": 1.0})

    def test_jsonl_handoff_factory_resolves_relative_workspace_path(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            adapter, info = create_action_adapter(
                {"adapter": {"type": "jsonl_handoff", "path": "logs/actions.jsonl"}},
                tmpdir,
            )

            self.assertIsInstance(adapter, JsonlHandoffDogAdapter)
            self.assertEqual(info.adapter_type, "jsonl_handoff")
            self.assertEqual(info.details["path"], str(Path(tmpdir) / "logs/actions.jsonl"))

    def test_unknown_adapter_type_is_rejected(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            with self.assertRaises(ValueError):
                create_action_adapter({"adapter": {"type": "unsafe_direct"}}, tmpdir)


if __name__ == "__main__":
    unittest.main()
