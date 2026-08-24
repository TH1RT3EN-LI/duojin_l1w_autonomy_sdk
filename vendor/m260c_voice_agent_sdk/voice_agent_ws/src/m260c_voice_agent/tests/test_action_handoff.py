import json
import tempfile
import unittest
from pathlib import Path

from m260c_voice_agent.action_handoff import (
    append_result,
    read_cursor,
    read_handoff_events,
    write_cursor,
)


class ActionHandoffTest(unittest.TestCase):
    def test_read_handoff_events_after_cursor_with_limit(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = Path(tmpdir) / "actions.jsonl"
            path.write_text(
                "\n".join(
                    [
                        json.dumps({"intent": {"name": "stop", "parameters": {}}}),
                        json.dumps({"intent": {"name": "move_forward", "parameters": {"duration_s": 1.0}}}),
                        json.dumps({"intent": {"name": "stand", "parameters": {}}}),
                    ]
                )
                + "\n",
                encoding="utf-8",
            )

            events = read_handoff_events(path, after_line=1, limit=1)

            self.assertEqual(len(events), 1)
            self.assertEqual(events[0].line_number, 2)
            self.assertEqual(events[0].payload["intent"]["name"], "move_forward")

    def test_cursor_read_write(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = Path(tmpdir) / "cursor.txt"

            self.assertEqual(read_cursor(path), 0)
            write_cursor(path, 12)
            self.assertEqual(read_cursor(path), 12)

    def test_append_result_writes_simulated_ack(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            result_log = Path(tmpdir) / "results.jsonl"
            action_log = Path(tmpdir) / "actions.jsonl"
            action_log.write_text(json.dumps({"intent": {"name": "stop", "parameters": {}}}) + "\n", encoding="utf-8")
            event = read_handoff_events(action_log)[0]

            append_result(result_log, event)

            rows = result_log.read_text(encoding="utf-8").splitlines()
            self.assertEqual(len(rows), 1)
            result = json.loads(rows[0])
            self.assertEqual(result["handoff_line"], 1)
            self.assertEqual(result["status"], "simulated_ack")
            self.assertEqual(result["intent"]["name"], "stop")

    def test_invalid_json_is_reported(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            path = Path(tmpdir) / "actions.jsonl"
            path.write_text("{not json}\n", encoding="utf-8")

            with self.assertRaises(ValueError):
                read_handoff_events(path)


if __name__ == "__main__":
    unittest.main()
