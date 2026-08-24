from __future__ import annotations

import json
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path
from typing import Any

from .action_fsm import ActionIntent, ActionResult
from .mock_dog import MockDogAdapter


@dataclass(frozen=True)
class AdapterInfo:
    adapter_type: str
    robot_state: str
    details: dict[str, Any]


class JsonlHandoffDogAdapter:
    """Append confirmed action requests to JSONL for an external robot bridge."""

    def __init__(self, path: str | Path):
        self.path = Path(path)
        self.path.parent.mkdir(parents=True, exist_ok=True)

    def execute(self, intent: ActionIntent) -> ActionResult:
        timestamp = datetime.now().astimezone().isoformat()
        record = {
            "timestamp": timestamp,
            "intent": intent.to_dict(),
            "status": "queued",
        }
        with self.path.open("a", encoding="utf-8") as handle:
            handle.write(json.dumps(record, ensure_ascii=False, sort_keys=True) + "\n")
        return ActionResult(
            accepted=True,
            action=intent.name,
            status="queued_to_jsonl_handoff",
            message=f"Queued {intent.name} for external robot bridge.",
            details={"path": str(self.path), "timestamp": timestamp, "parameters": intent.parameters},
        )


def create_action_adapter(actions_cfg: dict[str, Any], workspace: str | Path) -> tuple[Any, AdapterInfo]:
    adapter_cfg = dict(actions_cfg.get("adapter", {"type": "mock"}))
    adapter_type = str(adapter_cfg.get("type", "mock")).lower()
    workspace_path = Path(workspace)

    if adapter_type == "mock":
        return (
            MockDogAdapter(),
            AdapterInfo(
                adapter_type="mock",
                robot_state="mock adapter active; real robot action API is not configured",
                details={},
            ),
        )

    if adapter_type == "jsonl_handoff":
        raw_path = adapter_cfg.get("path", "logs/action_handoff/actions.jsonl")
        path = Path(raw_path).expanduser()
        if not path.is_absolute():
            path = workspace_path / path
        return (
            JsonlHandoffDogAdapter(path),
            AdapterInfo(
                adapter_type="jsonl_handoff",
                robot_state=f"jsonl handoff adapter active; confirmed actions are queued at {path}",
                details={"path": str(path)},
            ),
        )

    raise ValueError(f"Unsupported action adapter type: {adapter_type}")


def validate_action_adapter_config(actions_cfg: dict[str, Any]) -> tuple[bool, str, dict[str, Any]]:
    adapter_cfg = dict(actions_cfg.get("adapter", {"type": "mock"}))
    adapter_type = str(adapter_cfg.get("type", "mock")).lower()
    if adapter_type == "mock":
        return True, "mock action adapter configured", {"type": "mock"}
    if adapter_type == "jsonl_handoff":
        path = str(adapter_cfg.get("path", "logs/action_handoff/actions.jsonl"))
        if not path.strip():
            return False, "jsonl_handoff adapter path is empty", {"type": adapter_type, "path": path}
        return True, "jsonl handoff action adapter configured", {"type": adapter_type, "path": path}
    return False, f"unsupported action adapter type: {adapter_type}", {"type": adapter_type}
