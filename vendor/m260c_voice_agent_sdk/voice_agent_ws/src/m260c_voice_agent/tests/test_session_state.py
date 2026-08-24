import unittest

from m260c_voice_agent.action_fsm import ActionDecision, ActionIntent, ActionResult
from m260c_voice_agent.session_state import ConversationState


class ConversationStateTest(unittest.TestCase):
    def test_empty_summary_is_explicit(self):
        state = ConversationState()

        self.assertEqual(state.render_recent_summary(), "No prior summary.")

    def test_summary_keeps_recent_turns_only(self):
        state = ConversationState(max_turns=2)

        state.add_turn("one", "first")
        state.add_turn("two", "second")
        state.add_turn("three", "third")
        summary = state.render_recent_summary()

        self.assertNotIn("one", summary)
        self.assertIn("two", summary)
        self.assertIn("three", summary)

    def test_summary_includes_action_decision(self):
        state = ConversationState()
        decision = ActionDecision(
            status="executed",
            message="ok",
            intent=ActionIntent("stop"),
            result=ActionResult(True, "stop", "mock_executed", "ok"),
        )

        state.add_turn("停止", "已经停止", decision)
        summary = state.render_recent_summary()

        self.assertIn("user=停止", summary)
        self.assertIn("assistant=已经停止", summary)
        self.assertIn("action=executed:stop/mock_executed", summary)

    def test_summary_compacts_long_text(self):
        state = ConversationState(max_field_chars=40)

        state.add_turn("x" * 120, "y" * 120)
        summary = state.render_recent_summary()

        self.assertIn("xxx", summary)
        self.assertIn("...", summary)
        self.assertLess(len(summary), 140)


if __name__ == "__main__":
    unittest.main()
