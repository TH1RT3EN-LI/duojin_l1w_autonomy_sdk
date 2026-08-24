from __future__ import annotations

import argparse
import json
import subprocess
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .action_handoff import HandoffEvent, default_paths, read_cursor, read_handoff_events, write_cursor


@dataclass(frozen=True)
class CommandBridgeConfig:
    bridge_id: str
    commands: dict[str, list[str]]
    timeout_s: float = 10.0
    advance_on_fail: bool = True
    require_execution_evidence: bool = True


@dataclass
class BridgeRunResult:
    timestamp: str
    handoff_line: int
    status: str
    bridge_id: str
    intent: dict[str, Any] | None
    action: str | None
    returncode: int | None = None
    stdout: str = ""
    stderr: str = ""
    error: str | None = None
    execution_evidence: dict[str, Any] | None = None


@dataclass
class BridgeRunSummary:
    timestamp: str
    handoff_log: str
    cursor: str
    result_log: str
    bridge_id: str
    processed: int
    succeeded: int
    failed: int
    cursor_before: int
    cursor_after: int
    results: list[BridgeRunResult] = field(default_factory=list)


def load_command_bridge_config(path: str | Path) -> CommandBridgeConfig:
    config_path = Path(path)
    with config_path.open(encoding="utf-8") as handle:
        payload = json.load(handle)
    if not isinstance(payload, dict):
        raise ValueError(f"Command bridge config must be a JSON object: {config_path}")
    bridge_id = str(payload.get("bridge_id", "")).strip()
    if not bridge_id:
        raise ValueError("Command bridge config requires a non-empty bridge_id")
    raw_commands = payload.get("commands")
    if not isinstance(raw_commands, dict) or not raw_commands:
        raise ValueError("Command bridge config requires a non-empty commands object")
    commands: dict[str, list[str]] = {}
    for action, command in raw_commands.items():
        if not isinstance(action, str) or not action.strip():
            raise ValueError("Command bridge action names must be non-empty strings")
        if not isinstance(command, list) or not command or not all(isinstance(part, str) and part for part in command):
            raise ValueError(f"Command for action {action!r} must be a non-empty string array")
        commands[action] = list(command)
    return CommandBridgeConfig(
        bridge_id=bridge_id,
        commands=commands,
        timeout_s=float(payload.get("timeout_s", 10.0)),
        advance_on_fail=bool(payload.get("advance_on_fail", True)),
        require_execution_evidence=bool(payload.get("require_execution_evidence", True)),
    )


def intent_name(event: HandoffEvent) -> str | None:
    intent = event.payload.get("intent")
    if isinstance(intent, dict) and isinstance(intent.get("name"), str):
        return intent["name"]
    return None


def run_event_command(event: HandoffEvent, config: CommandBridgeConfig, cwd: Path | None = None) -> BridgeRunResult:
    action = intent_name(event)
    intent = event.payload.get("intent") if isinstance(event.payload.get("intent"), dict) else None
    timestamp = datetime.now().astimezone().isoformat()
    if action is None:
        return BridgeRunResult(
            timestamp=timestamp,
            handoff_line=event.line_number,
            status="failed",
            bridge_id=config.bridge_id,
            intent=intent,
            action=None,
            error="handoff event has no intent.name",
        )
    command = config.commands.get(action)
    if command is None:
        return BridgeRunResult(
            timestamp=timestamp,
            handoff_line=event.line_number,
            status="failed",
            bridge_id=config.bridge_id,
            intent=intent,
            action=action,
            error=f"no command configured for action {action!r}",
        )
    try:
        completed = subprocess.run(
            command,
            input=json.dumps(event.payload, ensure_ascii=False),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=max(0.1, config.timeout_s),
            cwd=str(cwd) if cwd is not None else None,
        )
        evidence = parse_execution_evidence(completed.stdout)
        if completed.returncode == 0 and config.require_execution_evidence and evidence is None:
            return BridgeRunResult(
                timestamp=timestamp,
                handoff_line=event.line_number,
                status="failed",
                bridge_id=config.bridge_id,
                intent=intent,
                action=action,
                returncode=completed.returncode,
                stdout=completed.stdout,
                stderr=completed.stderr,
                error="command returned 0 but did not emit JSON execution evidence on stdout",
            )
        return BridgeRunResult(
            timestamp=timestamp,
            handoff_line=event.line_number,
            status="executed" if completed.returncode == 0 else "failed",
            bridge_id=config.bridge_id,
            intent=intent,
            action=action,
            returncode=completed.returncode,
            stdout=completed.stdout,
            stderr=completed.stderr,
            error=None if completed.returncode == 0 else f"command returned {completed.returncode}",
            execution_evidence=evidence,
        )
    except Exception as exc:
        return BridgeRunResult(
            timestamp=timestamp,
            handoff_line=event.line_number,
            status="failed",
            bridge_id=config.bridge_id,
            intent=intent,
            action=action,
            error=f"{type(exc).__name__}: {exc}",
        )


def parse_execution_evidence(stdout: str) -> dict[str, Any] | None:
    for raw_line in reversed(stdout.splitlines()):
        line = raw_line.strip()
        if not line:
            continue
        try:
            payload = json.loads(line)
        except json.JSONDecodeError:
            return None
        return payload if isinstance(payload, dict) else None
    return None


def append_bridge_result(path: str | Path, result: BridgeRunResult) -> None:
    result_path = Path(path)
    result_path.parent.mkdir(parents=True, exist_ok=True)
    with result_path.open("a", encoding="utf-8") as handle:
        handle.write(json.dumps(asdict(result), ensure_ascii=False, sort_keys=True) + "\n")


def run_command_bridge(
    *,
    handoff_log: Path,
    cursor_path: Path,
    result_log: Path,
    config: CommandBridgeConfig,
    limit: int = 20,
    cwd: Path | None = None,
) -> BridgeRunSummary:
    cursor_before = read_cursor(cursor_path)
    events = read_handoff_events(handoff_log, after_line=cursor_before, limit=max(0, limit))
    results: list[BridgeRunResult] = []
    cursor_after = cursor_before
    for event in events:
        result = run_event_command(event, config, cwd=cwd)
        append_bridge_result(result_log, result)
        results.append(result)
        if result.status == "executed" or config.advance_on_fail:
            cursor_after = event.line_number
            write_cursor(cursor_path, cursor_after)
    return BridgeRunSummary(
        timestamp=datetime.now().astimezone().isoformat(),
        handoff_log=str(handoff_log),
        cursor=str(cursor_path),
        result_log=str(result_log),
        bridge_id=config.bridge_id,
        processed=len(results),
        succeeded=sum(1 for result in results if result.status == "executed"),
        failed=sum(1 for result in results if result.status != "executed"),
        cursor_before=cursor_before,
        cursor_after=cursor_after,
        results=results,
    )


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Consume action handoff JSONL events with a configured command bridge.")
    parser.add_argument("--workspace", default=".", help="Voice-agent workspace used for default log paths.")
    parser.add_argument("--config", required=True, help="Command bridge JSON config.")
    parser.add_argument("--path", default="", help="Action handoff JSONL path. Defaults under workspace logs.")
    parser.add_argument("--cursor", default="", help="Cursor file path. Defaults under workspace logs.")
    parser.add_argument("--result-log", default="", help="Bridge result JSONL path. Defaults under workspace logs.")
    parser.add_argument("--limit", type=int, default=20)
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve()
    default_handoff, default_cursor, default_results = default_paths(workspace)
    handoff_log = Path(args.path).expanduser().resolve() if args.path else default_handoff
    cursor_path = Path(args.cursor).expanduser().resolve() if args.cursor else default_cursor
    result_log = Path(args.result_log).expanduser().resolve() if args.result_log else default_results
    config = load_command_bridge_config(args.config)
    summary = run_command_bridge(
        handoff_log=handoff_log,
        cursor_path=cursor_path,
        result_log=result_log,
        config=config,
        limit=args.limit,
        cwd=workspace,
    )
    if args.json:
        print(json.dumps(asdict(summary), ensure_ascii=False, indent=2))
    else:
        print(
            f"Bridge {summary.bridge_id}: processed={summary.processed} "
            f"succeeded={summary.succeeded} failed={summary.failed} cursor={summary.cursor_after}"
        )
    return 1 if summary.failed else 0


if __name__ == "__main__":
    raise SystemExit(main())
