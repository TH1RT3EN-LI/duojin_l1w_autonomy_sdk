import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.dialogue_http_acceptance import build_report, render_markdown, write_report


def append_event(path: Path, event: str, timestamp: str, **details):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps({"event": event, "timestamp": timestamp, "details": details}, ensure_ascii=False) + "\n")


def append_turn(path: Path, **payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(payload, ensure_ascii=False) + "\n")


class DialogueHttpAcceptanceTest(unittest.TestCase):
    def test_missing_non_dry_run_dialogue_start(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "dialogue_started", "2026-08-01T01:00:00+08:00", dry_run=True)

            report = build_report(workspace)
            rendered = render_markdown(report)

            self.assertEqual(report.status, "missing")
            self.assertIn("No non-dry-run dialogue_started", rendered)

    def test_non_dry_run_dialogue_with_ok_session(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            session = workspace / "logs" / "voice_agent" / "run" / "session.jsonl"
            for turn_id in [1, 2]:
                append_turn(
                    session,
                    turn_id=turn_id,
                    input_transcript=f"问题{turn_id}",
                    assistant_text=f"回答{turn_id}",
                    qwen_event_types=["response.audio.delta"],
                    audio_metrics={"rms": 1000, "voiced_pct": 40},
                )
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "dialogue_started", "2026-08-01T01:00:00+08:00", dry_run=False, request_id="r1", command=["run_voice_agent.sh"])
            append_event(log_path, "dialogue_finished", "2026-08-01T01:01:00+08:00", returncode=0, session_path=str(session))

            report = build_report(workspace, min_turns=2, require_qwen=True)
            json_path, md_path = write_report(report, workspace / "reports" / "dialogue_http_acceptance" / "test")

            self.assertEqual(report.status, "ok")
            self.assertEqual(report.session_path, str(session))
            self.assertEqual(report.session_report.total_turns, 2)
            self.assertTrue(json_path.exists())
            self.assertTrue(md_path.exists())

    def test_session_below_min_turns_fails(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = Path(tmpdir)
            session = workspace / "logs" / "voice_agent" / "run" / "session.jsonl"
            append_turn(
                session,
                turn_id=1,
                input_transcript="问题",
                assistant_text="回答",
                qwen_event_types=["response.audio.delta"],
                audio_metrics={"rms": 1000, "voiced_pct": 40},
            )
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "dialogue_started", "2026-08-01T01:00:00+08:00", dry_run=False)
            append_event(log_path, "dialogue_stopped", "2026-08-01T01:01:00+08:00", session_path=str(session))

            report = build_report(workspace, min_turns=2, require_qwen=True)

            self.assertEqual(report.status, "fail")
            self.assertIn("below required minimum", " ".join(report.issues))


if __name__ == "__main__":
    unittest.main()
