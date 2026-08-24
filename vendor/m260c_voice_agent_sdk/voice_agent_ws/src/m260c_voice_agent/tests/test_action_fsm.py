import unittest

from m260c_voice_agent.action_fsm import ActionFSM, ActionIntent, ActionRegistry, extract_action_intent
from m260c_voice_agent.mock_dog import MockDogAdapter


CONFIG = {
    "confirmation_timeout_s": 1,
    "actions": {
        "stop": {"direct": True, "aliases": ["stop", "停止"], "parameters": {}},
        "move_forward": {
            "requires_confirmation": True,
            "aliases": ["forward", "前进"],
            "parameters": {
                "duration_s": {"type": "number", "min": 0.1, "max": 3.0, "default": 1.0},
                "speed": {"type": "number", "min": 0.05, "max": 0.4, "default": 0.15},
            },
        },
    },
}


class ActionFsmTest(unittest.TestCase):
    def setUp(self):
        self.adapter = MockDogAdapter()
        self.fsm = ActionFSM(ActionRegistry(CONFIG), self.adapter)

    def test_stop_executes_without_confirmation(self):
        decision = self.fsm.submit_intent(ActionIntent("stop"))
        self.assertEqual(decision.status, "executed")
        self.assertFalse(decision.action_confirmed)
        self.assertEqual(self.adapter.history[0].name, "stop")

    def test_motion_requires_confirmation(self):
        decision = self.fsm.submit_intent(ActionIntent("move_forward"))
        self.assertEqual(decision.status, "needs_confirmation")
        self.assertEqual(len(self.adapter.history), 0)

        confirmed = self.fsm.handle_user_text("确认执行")
        self.assertEqual(confirmed.status, "executed")
        self.assertTrue(confirmed.action_confirmed)
        self.assertEqual(self.adapter.history[0].parameters["duration_s"], 1.0)

    def test_denial_does_not_execute_pending_action(self):
        self.fsm.submit_intent(ActionIntent("move_forward"))
        decision = self.fsm.handle_user_text("不要")
        self.assertEqual(decision.status, "cancelled")
        self.assertEqual(len(self.adapter.history), 0)

    def test_timeout_clears_pending_action(self):
        self.fsm.submit_intent(ActionIntent("move_forward"), now=10.0)
        decision = self.fsm.handle_user_text("确认", now=12.0)
        self.assertEqual(decision.status, "expired")
        self.assertEqual(len(self.adapter.history), 0)

    def test_unknown_action_is_rejected(self):
        decision = self.fsm.submit_intent(ActionIntent("fly"))
        self.assertEqual(decision.status, "rejected")
        self.assertEqual(len(self.adapter.history), 0)

    def test_extract_action_intent_from_json_text(self):
        intent = extract_action_intent('please do {"action_intent":{"name":"stop","parameters":{}}}')
        self.assertIsNotNone(intent)
        self.assertEqual(intent.name, "stop")


if __name__ == "__main__":
    unittest.main()
