import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.session_analysis import analyze_session, latest_session_path, render_markdown


class SessionAnalysisTest(unittest.TestCase):
    def test_analyze_live_qwen_candidate(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            session = Path(tmpdir) / "session.jsonl"
            rows = [
                {
                    "turn_id": 1,
                    "input_transcript": "你是谁",
                    "assistant_text": "我是语音助手",
                    "qwen_event_types": ["response.created", "response.done"],
                    "audio_metrics": {"rms": 1000, "voiced_pct": 42.5},
                    "error": None,
                },
                {
                    "turn_id": 2,
                    "input_transcript": "停止",
                    "assistant_text": "已停止",
                    "qwen_event_types": ["response.done"],
                    "tool_call": {"name": "stop"},
                    "action_result": {"status": "mock_executed"},
                    "audio_metrics": {"rms": 1200, "voiced_pct": 50.0},
                    "error": None,
                },
            ]
            session.write_text("\n".join(json.dumps(row, ensure_ascii=False) for row in rows), encoding="utf-8")

            report = analyze_session(session, min_turns=2, require_qwen=True)
            rendered = render_markdown(report)

            self.assertEqual(report.status, "ok")
            self.assertTrue(report.live_qwen_candidate)
            self.assertEqual(report.total_turns, 2)
            self.assertEqual(report.qwen_event_turns, 2)
            self.assertEqual(report.action_turns, 1)
            self.assertEqual(report.avg_rms, 1100.0)
            self.assertIn("M260C Voice Agent Session Analysis Report", rendered)
            self.assertIn("| Qwen event turns | 2 |", rendered)

    def test_require_qwen_fails_without_qwen_events(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            session = Path(tmpdir) / "session.jsonl"
            session.write_text(
                json.dumps({"turn_id": 1, "input_transcript": "停止", "assistant_text": "已停止"}),
                encoding="utf-8",
            )

            report = analyze_session(session, require_qwen=True)

            self.assertEqual(report.status, "fail")
            self.assertIn("required Qwen realtime evidence is absent", "\n".join(report.issues))

    def test_parse_errors_fail_report(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            session = Path(tmpdir) / "session.jsonl"
            session.write_text('{"turn_id": 1}\nnot-json\n', encoding="utf-8")

            report = analyze_session(session)

            self.assertEqual(report.status, "fail")
            self.assertEqual(report.total_turns, 1)
            self.assertEqual(len(report.parse_errors), 1)

    def test_latest_session_path(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            root = Path(tmpdir)
            old = root / "logs" / "voice_agent" / "20260701_000000"
            new = root / "logs" / "voice_agent" / "20260702_000000"
            old.mkdir(parents=True)
            new.mkdir(parents=True)
            (old / "session.jsonl").write_text("{}", encoding="utf-8")
            (new / "session.jsonl").write_text("{}", encoding="utf-8")

            self.assertEqual(latest_session_path(root), new / "session.jsonl")


if __name__ == "__main__":
    unittest.main()
