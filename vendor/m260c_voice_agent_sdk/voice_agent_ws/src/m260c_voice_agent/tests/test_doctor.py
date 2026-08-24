import unittest

from m260c_voice_agent.doctor import (
    _configured_device_seen,
    check_actions_config,
    check_audio_config,
    check_model_config,
    check_vision_config,
    summarize,
    CheckResult,
)


class DoctorTest(unittest.TestCase):
    def test_model_config_requires_manual_turn_detection(self):
        result = check_model_config(
            {
                "model": "qwen3.5-omni-flash-realtime-2026-03-15",
                "input_audio_format": "pcm",
                "output_audio_format": "pcm",
                "output_sample_rate": 24000,
                "manual_turn_detection": True,
            }
        )
        self.assertEqual(result.status, "ok")

        bad = check_model_config(
            {
                "model": "qwen3.5-omni-flash-realtime-2026-03-15",
                "input_audio_format": "pcm",
                "output_audio_format": "pcm",
                "output_sample_rate": 24000,
                "manual_turn_detection": False,
            }
        )
        self.assertEqual(bad.status, "fail")
        self.assertIn("manual_turn_detection", bad.message)

    def test_audio_config_rejects_short_turn_gate(self):
        result = check_audio_config(
            {
                "input_sample_rate": 16000,
                "input_sample_width": 2,
                "input_channels": 1,
                "frame_ms": 20,
                "alsa_device": "hw:CARD=XFMDPV0018,DEV=0",
                "playback": {"alsa_device": "plughw:CARD=Device,DEV=0"},
                "vad": {"min_turn_ms": 900, "min_voiced_pct": 18},
            }
        )
        self.assertEqual(result.status, "ok")

        bad = check_audio_config(
            {
                "input_sample_rate": 16000,
                "input_sample_width": 2,
                "input_channels": 1,
                "frame_ms": 20,
                "vad": {"min_turn_ms": 200, "min_voiced_pct": 0},
            }
        )
        self.assertEqual(bad.status, "fail")
        self.assertIn("min_turn_ms", bad.message)

    def test_actions_allow_only_stop_direct(self):
        result = check_actions_config(
            {
                "actions": {
                    "stop": {"direct": True, "parameters": {}},
                    "move_forward": {"requires_confirmation": True, "parameters": {}},
                }
            }
        )
        self.assertEqual(result.status, "ok")

        bad = check_actions_config(
            {
                "actions": {
                    "stop": {"direct": True, "parameters": {}},
                    "move_forward": {"direct": True, "parameters": {}},
                }
            }
        )
        self.assertEqual(bad.status, "fail")
        self.assertIn("Only stop", bad.message)

    def test_configured_card_name_matches_alsa_listing(self):
        output = "card 0: XFMDPV0018 [XFM-DP-V0.0.18], device 0: USB Audio"
        self.assertTrue(_configured_device_seen("hw:CARD=XFMDPV0018,DEV=0", output))
        self.assertTrue(_configured_device_seen("plughw:CARD=XFMDPV0018,DEV=0", output))
        self.assertFalse(_configured_device_seen("hw:CARD=Other,DEV=0", output))

    def test_vision_config_allows_disabled_but_rejects_bad_enabled_source(self):
        disabled = check_vision_config({"enabled": False, "source": "static_file"})
        self.assertEqual(disabled.status, "warn")

        enabled = check_vision_config({"enabled": True, "source": "static_file", "snapshot_path": "camera.jpg"})
        self.assertEqual(enabled.status, "ok")

        bad = check_vision_config({"enabled": True, "source": "command", "command": []})
        self.assertEqual(bad.status, "fail")

    def test_summarize_counts_statuses(self):
        summary = summarize(
            [
                CheckResult("a", "ok", "ok"),
                CheckResult("b", "warn", "warn"),
                CheckResult("c", "fail", "fail"),
                CheckResult("d", "ok", "ok"),
            ]
        )
        self.assertEqual(summary, {"ok": 2, "warn": 1, "fail": 1})


if __name__ == "__main__":
    unittest.main()
