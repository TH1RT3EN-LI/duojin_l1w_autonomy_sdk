import unittest
from types import SimpleNamespace

from m260c_voice_agent.action_fsm import ActionFSM, ActionRegistry
from m260c_voice_agent.mock_dog import MockDogAdapter
from m260c_voice_agent.runner import (
    action_text_for_response,
    build_audio_metrics,
    decide_action_for_turn,
    local_structured_text_for_decision,
    playback_guard_error,
    qwen_event_types,
    spoken_text_for_response,
)


CONFIG = {
    "confirmation_timeout_s": 20,
    "actions": {
        "stop": {"direct": True, "aliases": ["停止"], "parameters": {}},
        "move_forward": {
            "requires_confirmation": True,
            "aliases": ["前进"],
            "parameters": {"duration_s": {"type": "number", "min": 0.1, "max": 3.0, "default": 1.0}},
        },
        "turn_left": {
            "requires_confirmation": True,
            "aliases": ["左转"],
            "parameters": {
                "angle_deg": {"type": "number", "min": 5, "max": 90, "default": 30},
                "speed": {"type": "number", "min": 0.05, "max": 0.4, "default": 0.2},
            },
        },
    },
}


class RunnerActionFlowTest(unittest.TestCase):
    def setUp(self):
        self.adapter = MockDogAdapter()
        self.fsm = ActionFSM(ActionRegistry(CONFIG), self.adapter)

    def test_assistant_json_intent_then_user_transcript_confirmation_executes(self):
        intent, decision = decide_action_for_turn(
            '{"action_intent":{"name":"move_forward","parameters":{"duration_s":1.5}}}',
            "向前走一点",
            self.fsm,
        )

        self.assertIsNotNone(intent)
        self.assertEqual(decision.status, "needs_confirmation")
        self.assertEqual(len(self.adapter.history), 0)

        intent, decision = decide_action_for_turn("好的", "确认执行", self.fsm)

        self.assertIsNone(intent)
        self.assertEqual(decision.status, "executed")
        self.assertTrue(decision.action_confirmed)
        self.assertEqual(self.adapter.history[0].name, "move_forward")
        self.assertEqual(self.adapter.history[0].parameters["duration_s"], 1.5)

    def test_user_transcript_cancellation_clears_pending_action(self):
        decide_action_for_turn(
            '{"action_intent":{"name":"move_forward","parameters":{}}}',
            "前进",
            self.fsm,
        )

        intent, decision = decide_action_for_turn("明白", "不要执行", self.fsm)

        self.assertIsNone(intent)
        self.assertEqual(decision.status, "cancelled")
        self.assertEqual(len(self.adapter.history), 0)

    def test_user_transcript_rule_fallback_handles_direct_stop(self):
        intent, decision = decide_action_for_turn("我会停下。", "停止", self.fsm)

        self.assertIsNotNone(intent)
        self.assertEqual(decision.status, "executed")
        self.assertFalse(decision.action_confirmed)
        self.assertEqual(self.adapter.history[0].name, "stop")

    def test_non_action_conversation_returns_no_decision(self):
        intent, decision = decide_action_for_turn("你好。", "你是谁", self.fsm)

        self.assertIsNone(intent)
        self.assertIsNone(decision)

    def test_structured_text_is_used_for_action_and_spoken_text_stays_clean(self):
        response = SimpleNamespace(
            assistant_spoken_text="收到，准备左转。",
            assistant_structured_text='{"action_intent":{"name":"turn_left","parameters":{"angle_deg":90,"speed":0.2}}}',
            assistant_text='收到，准备左转。{"action_intent":{"name":"turn_left","parameters":{"angle_deg":90,"speed":0.2}}}',
        )

        intent, decision = decide_action_for_turn(action_text_for_response(response), "小车左转", self.fsm)

        self.assertEqual(spoken_text_for_response(response), "收到，准备左转。")
        self.assertIsNone(playback_guard_error(response))
        self.assertIsNotNone(intent)
        self.assertEqual(decision.status, "needs_confirmation")
        self.assertEqual(decision.intent.parameters["speed"], 0.2)
        self.assertIn('"action_intent"', local_structured_text_for_decision(decision))
        self.assertIn('"turn_left"', local_structured_text_for_decision(decision))

    def test_playback_guard_blocks_spoken_markup(self):
        response = SimpleNamespace(assistant_spoken_text='```json\n{"action_intent":{}}\n```')

        self.assertIn("Suppressed assistant audio", playback_guard_error(response))

    def test_playback_guard_blocks_markdown_spoken_text(self):
        response = SimpleNamespace(assistant_spoken_text="# 标题\n- 第一项")

        self.assertIn("Suppressed assistant audio", playback_guard_error(response))

    def test_playback_guard_blocks_audio_when_no_clean_spoken_transcript_exists(self):
        response = SimpleNamespace(
            assistant_spoken_text="",
            assistant_structured_text='```json\n{"answer":"ok"}\n```',
            assistant_text='```json\n{"answer":"ok"}\n```',
            audio_pcm=b"\x00\x01",
        )

        self.assertIn("no clean spoken transcript", playback_guard_error(response))

    def test_qwen_trace_helpers_build_session_evidence_fields(self):
        response = SimpleNamespace(raw_events=[{"type": "response.created"}, {"type": "response.done"}])
        metrics = build_audio_metrics(b"\x01\x00\x02\x00", 99, {"rms": 12.6, "voiced_pct": 50.0, "clip_pct": 0.0})

        self.assertEqual(qwen_event_types(response), ["response.created", "response.done"])
        self.assertEqual(metrics["bytes"], 4)
        self.assertEqual(metrics["peak_rms"], 99)
        self.assertEqual(metrics["rms"], 12)
        self.assertEqual(metrics["voiced_pct"], 50.0)


if __name__ == "__main__":
    unittest.main()
