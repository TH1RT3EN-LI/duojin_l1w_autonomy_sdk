import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.guide_playback_acceptance import build_report, render_markdown, write_report


def write_json(path: Path, payload):
    path.parent.mkdir(parents=True, exist_ok=True)
    path.write_text(json.dumps(payload, ensure_ascii=False), encoding="utf-8")


def append_event(path: Path, event: str, timestamp: str, **details):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps({"event": event, "timestamp": timestamp, "details": details}, ensure_ascii=False) + "\n")


def make_workspace(tmpdir: str) -> Path:
    workspace = Path(tmpdir)
    write_json(
        workspace / "site_content" / "guide_scenes.json",
        {
            "scenes": [
                {"id": "entrance", "title": "入口导览", "text": "欢迎。", "audio_file": "site_content/guide_audio/entrance.wav"},
                {"id": "closing", "title": "结束说明", "text": "结束。", "audio_file": "site_content/guide_audio/closing.wav"},
            ]
        },
    )
    return workspace


class GuidePlaybackAcceptanceTest(unittest.TestCase):
    def test_required_scene_ok_from_non_dry_run_start_and_finish(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "guide_play_started", "2026-08-01T01:00:00+08:00", scene_id="entrance", dry_run=True)
            append_event(log_path, "guide_play_started", "2026-08-01T01:01:00+08:00", scene_id="entrance", dry_run=False, request_id="r1", audio_file="/tmp/entrance.wav")
            append_event(log_path, "guide_play_finished", "2026-08-01T01:02:00+08:00", scene_id="entrance", returncode=0)

            report = build_report(workspace, required_scenes=["entrance"])
            rendered = render_markdown(report)

            self.assertEqual(report.status, "ok")
            result = report.scene_results[0]
            self.assertEqual(result.scene_id, "entrance")
            self.assertEqual(result.status, "ok")
            self.assertEqual(result.returncode, 0)
            self.assertIn("M260C Guide Playback Acceptance Report", rendered)

    def test_missing_required_scene_marks_report_incomplete(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "guide_play_started", "2026-08-01T01:01:00+08:00", scene_id="entrance", dry_run=False)
            append_event(log_path, "guide_play_finished", "2026-08-01T01:02:00+08:00", scene_id="entrance", returncode=0)

            report = build_report(workspace)

            self.assertEqual(report.status, "incomplete")
            statuses = {result.scene_id: result.status for result in report.scene_results}
            self.assertEqual(statuses["entrance"], "ok")
            self.assertEqual(statuses["closing"], "missing")

    def test_nonzero_finish_marks_fail_and_report_writes(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            workspace = make_workspace(tmpdir)
            log_path = workspace / "logs" / "control_service" / "events.jsonl"
            append_event(log_path, "guide_play_started", "2026-08-01T01:01:00+08:00", scene_id="closing", dry_run=False)
            append_event(log_path, "guide_play_finished", "2026-08-01T01:02:00+08:00", scene_id="closing", returncode=1)

            report = build_report(workspace, required_scenes=["closing"])
            json_path, md_path = write_report(report, workspace / "reports" / "guide_playback_acceptance" / "test")

            self.assertEqual(report.status, "fail")
            self.assertTrue(json_path.exists())
            self.assertTrue(md_path.exists())


if __name__ == "__main__":
    unittest.main()
