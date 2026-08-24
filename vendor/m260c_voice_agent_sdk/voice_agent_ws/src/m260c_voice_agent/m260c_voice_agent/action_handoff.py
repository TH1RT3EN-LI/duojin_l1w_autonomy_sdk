from __future__ import annotations

import argparse
import json
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Any


@dataclass(frozen=True)
class HandoffEvent:
    line_number: int
    payload: dict[str, Any]


def read_cursor(path: str | Path) -> int:
    cursor_path = Path(path)
    if not cursor_path.exists():
        return 0
    raw = cursor_path.read_text(encoding="utf-8").strip()
    if not raw:
        return 0
    try:
        value = int(raw)
    except ValueError as exc:
        raise ValueError(f"Invalid handoff cursor at {cursor_path}: {raw!r}") from exc
    return max(0, value)


def write_cursor(path: str | Path, line_number: int) -> None:
    cursor_path = Path(path)
    cursor_path.parent.mkdir(parents=True, exist_ok=True)
    cursor_path.write_text(f"{max(0, line_number)}\n", encoding="utf-8")


def read_handoff_events(path: str | Path, after_line: int = 0, limit: int | None = None) -> list[HandoffEvent]:
    handoff_path = Path(path)
    if not handoff_path.exists():
        return []

    events: list[HandoffEvent] = []
    with handoff_path.open("r", encoding="utf-8") as handle:
        for line_number, raw_line in enumerate(handle, start=1):
            if line_number <= after_line:
                continue
            line = raw_line.strip()
            if not line:
                continue
            try:
                payload = json.loads(line)
            except json.JSONDecodeError as exc:
                raise ValueError(f"Invalid JSON at {handoff_path}:{line_number}: {exc}") from exc
            if not isinstance(payload, dict):
                raise ValueError(f"Invalid handoff payload at {handoff_path}:{line_number}: expected object")
            events.append(HandoffEvent(line_number=line_number, payload=payload))
            if limit is not None and len(events) >= limit:
                break
    return events


def append_result(result_log: str | Path, event: HandoffEvent, status: str = "simulated_ack") -> None:
    path = Path(result_log)
    path.parent.mkdir(parents=True, exist_ok=True)
    record = {
        "timestamp": datetime.now().astimezone().isoformat(),
        "handoff_line": event.line_number,
        "status": status,
        "intent": event.payload.get("intent"),
    }
    with path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(record, ensure_ascii=False, sort_keys=True) + "\n")


def default_paths(workspace: str | Path) -> tuple[Path, Path, Path]:
    ws = Path(workspace)
    handoff = ws / "logs" / "action_handoff" / "actions.jsonl"
    cursor = ws / "logs" / "action_handoff" / "cursor.txt"
    results = ws / "logs" / "action_handoff" / "results.jsonl"
    return handoff, cursor, results


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Inspect or consume confirmed M260C voice-agent action handoff events.")
    parser.add_argument("--workspace", default=".", help="Voice-agent workspace used for default log paths.")
    parser.add_argument("--path", default="", help="Action handoff JSONL path. Defaults under workspace logs.")
    parser.add_argument("--cursor", default="", help="Cursor file path. Defaults under workspace logs.")
    parser.add_argument("--result-log", default="", help="Result JSONL path for --ack-simulated.")
    parser.add_argument("--limit", type=int, default=20)
    parser.add_argument("--consume", action="store_true", help="Advance cursor to the last emitted event.")
    parser.add_argument("--ack-simulated", action="store_true", help="Append simulated acknowledgements for emitted events.")
    parser.add_argument("--json", action="store_true", help="Print JSON instead of readable lines.")
    args = parser.parse_args(argv)

    default_handoff, default_cursor, default_results = default_paths(args.workspace)
    handoff_path = Path(args.path).expanduser() if args.path else default_handoff
    cursor_path = Path(args.cursor).expanduser() if args.cursor else default_cursor
    result_log = Path(args.result_log).expanduser() if args.result_log else default_results

    cursor = read_cursor(cursor_path) if args.consume else 0
    events = read_handoff_events(handoff_path, after_line=cursor, limit=max(0, args.limit))

    if args.json:
        print(json.dumps({"path": str(handoff_path), "cursor": cursor, "events": [event.__dict__ for event in events]}, ensure_ascii=False, indent=2))
    else:
        if not events:
            print(f"No handoff events found at {handoff_path} after line {cursor}.")
        for event in events:
            intent = event.payload.get("intent", {})
            name = intent.get("name", "<unknown>") if isinstance(intent, dict) else "<unknown>"
            parameters = intent.get("parameters", {}) if isinstance(intent, dict) else {}
            print(f"{event.line_number}: {name} {json.dumps(parameters, ensure_ascii=False, sort_keys=True)}")

    if args.ack_simulated:
        for event in events:
            append_result(result_log, event)

    if args.consume and events:
        write_cursor(cursor_path, events[-1].line_number)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())
