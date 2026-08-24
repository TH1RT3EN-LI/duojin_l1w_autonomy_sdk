from __future__ import annotations

import json
import re
import time
from dataclasses import asdict, dataclass, field
from pathlib import Path
from typing import Any, Protocol

from .config import load_json


@dataclass(frozen=True)
class ActionIntent:
    name: str
    parameters: dict[str, Any] = field(default_factory=dict)
    raw_text: str | None = None
    source: str = "model"

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


@dataclass(frozen=True)
class ActionResult:
    accepted: bool
    action: str
    status: str
    message: str
    details: dict[str, Any] = field(default_factory=dict)

    def to_dict(self) -> dict[str, Any]:
        return asdict(self)


@dataclass(frozen=True)
class ActionDecision:
    status: str
    message: str
    intent: ActionIntent | None = None
    should_execute: bool = False
    action_confirmed: bool = False
    result: ActionResult | None = None
    error: str | None = None

    def to_log_dict(self) -> dict[str, Any]:
        return {
            "status": self.status,
            "message": self.message,
            "intent": self.intent.to_dict() if self.intent else None,
            "should_execute": self.should_execute,
            "action_confirmed": self.action_confirmed,
            "result": self.result.to_dict() if self.result else None,
            "error": self.error,
        }


class ActionAdapter(Protocol):
    def execute(self, intent: ActionIntent) -> ActionResult:
        ...


class ActionRegistry:
    def __init__(self, config: dict[str, Any]):
        self.config = config
        self.actions: dict[str, dict[str, Any]] = dict(config.get("actions", {}))
        self.confirmation_timeout_s = float(config.get("confirmation_timeout_s", 20))
        self.alias_to_action: dict[str, str] = {}
        for name, spec in self.actions.items():
            self.alias_to_action[name.lower()] = name
            for alias in spec.get("aliases", []):
                self.alias_to_action[str(alias).lower()] = name

    @classmethod
    def from_file(cls, path: str | Path) -> "ActionRegistry":
        return cls(load_json(path))

    def normalize(self, intent: ActionIntent) -> tuple[ActionIntent | None, str | None]:
        name = self.canonical_name(intent.name)
        if not name:
            return None, f"Unknown action: {intent.name}"
        spec = self.actions[name]
        allowed_params = spec.get("parameters", {})
        incoming = dict(intent.parameters or {})
        unknown = sorted(set(incoming) - set(allowed_params))
        if unknown:
            return None, f"Unsupported parameter(s) for {name}: {', '.join(unknown)}"

        normalized: dict[str, Any] = {}
        for param_name, param_spec in allowed_params.items():
            if param_name in incoming:
                value = incoming[param_name]
            elif "default" in param_spec:
                value = param_spec["default"]
            elif param_spec.get("required"):
                return None, f"Missing required parameter for {name}: {param_name}"
            else:
                continue
            ok, normalized_value, error = self._validate_param(name, param_name, value, param_spec)
            if not ok:
                return None, error
            normalized[param_name] = normalized_value

        return (
            ActionIntent(name=name, parameters=normalized, raw_text=intent.raw_text, source=intent.source),
            None,
        )

    def canonical_name(self, name: str) -> str | None:
        return self.alias_to_action.get(str(name).lower())

    def requires_confirmation(self, name: str) -> bool:
        spec = self.actions[name]
        if spec.get("direct", False):
            return False
        return bool(spec.get("requires_confirmation", True))

    def intent_from_text(self, text: str) -> ActionIntent | None:
        lowered = text.lower()
        matches: list[tuple[int, str]] = []
        for alias, action_name in self.alias_to_action.items():
            if alias and alias in lowered:
                matches.append((len(alias), action_name))
        if not matches:
            return None
        matches.sort(reverse=True)
        return ActionIntent(name=matches[0][1], raw_text=text, source="rule")

    def _validate_param(
        self, action_name: str, param_name: str, value: Any, param_spec: dict[str, Any]
    ) -> tuple[bool, Any, str | None]:
        param_type = param_spec.get("type", "string")
        if param_type == "number":
            if isinstance(value, bool):
                return False, None, f"{action_name}.{param_name} must be a number"
            try:
                number = float(value)
            except (TypeError, ValueError):
                return False, None, f"{action_name}.{param_name} must be a number"
            if "min" in param_spec and number < float(param_spec["min"]):
                return False, None, f"{action_name}.{param_name} below minimum {param_spec['min']}"
            if "max" in param_spec and number > float(param_spec["max"]):
                return False, None, f"{action_name}.{param_name} above maximum {param_spec['max']}"
            return True, number, None
        if param_type == "integer":
            try:
                integer = int(value)
            except (TypeError, ValueError):
                return False, None, f"{action_name}.{param_name} must be an integer"
            if "min" in param_spec and integer < int(param_spec["min"]):
                return False, None, f"{action_name}.{param_name} below minimum {param_spec['min']}"
            if "max" in param_spec and integer > int(param_spec["max"]):
                return False, None, f"{action_name}.{param_name} above maximum {param_spec['max']}"
            return True, integer, None
        if param_type == "enum":
            allowed = param_spec.get("values", [])
            if value not in allowed:
                return False, None, f"{action_name}.{param_name} must be one of {allowed}"
            return True, value, None
        return True, str(value), None


class ActionFSM:
    affirmative_terms = ("yes", "confirm", "confirmed", "do it", "ok", "okay", "是", "确认", "可以", "执行")
    negative_terms = ("no", "cancel", "stop", "don't", "do not", "不用", "不要", "取消", "否", "别")

    def __init__(self, registry: ActionRegistry, adapter: ActionAdapter | None = None):
        self.registry = registry
        self.adapter = adapter
        self.pending: ActionIntent | None = None
        self.pending_expires_at = 0.0

    def submit_intent(self, intent: ActionIntent, now: float | None = None) -> ActionDecision:
        now = time.monotonic() if now is None else now
        normalized, error = self.registry.normalize(intent)
        if error or normalized is None:
            return ActionDecision(status="rejected", message=error or "Invalid action", intent=intent, error=error)

        if not self.registry.requires_confirmation(normalized.name):
            self.pending = None
            return self._execute(normalized, confirmed=False)

        self.pending = normalized
        self.pending_expires_at = now + self.registry.confirmation_timeout_s
        return ActionDecision(
            status="needs_confirmation",
            message=f"请确认是否执行动作 {normalized.name}: {normalized.parameters}",
            intent=normalized,
        )

    def handle_user_text(self, text: str, now: float | None = None) -> ActionDecision:
        now = time.monotonic() if now is None else now
        if self.pending and now > self.pending_expires_at:
            expired = self.pending
            self.pending = None
            return ActionDecision(status="expired", message="动作确认已超时，未执行。", intent=expired)

        direct_intent = self.registry.intent_from_text(text)
        if direct_intent:
            normalized_name = self.registry.canonical_name(direct_intent.name)
            if normalized_name == "stop":
                self.pending = None
                return self.submit_intent(direct_intent, now=now)
            if self.pending and normalized_name and normalized_name != self.pending.name:
                self.pending = None
                return self.submit_intent(direct_intent, now=now)

        if not self.pending:
            return ActionDecision(status="idle", message="没有待确认动作。")

        lowered = text.lower()
        if any(term in lowered for term in self.negative_terms):
            cancelled = self.pending
            self.pending = None
            return ActionDecision(status="cancelled", message="已取消待确认动作。", intent=cancelled)
        if any(term in lowered for term in self.affirmative_terms):
            confirmed = self.pending
            self.pending = None
            return self._execute(confirmed, confirmed=True)

        return ActionDecision(status="waiting", message="仍在等待确认或取消。", intent=self.pending)

    def _execute(self, intent: ActionIntent, confirmed: bool) -> ActionDecision:
        if self.adapter is None:
            result = ActionResult(
                accepted=True,
                action=intent.name,
                status="accepted_without_adapter",
                message="No adapter configured; action accepted but not sent.",
            )
        else:
            result = self.adapter.execute(intent)
        status = "executed" if result.accepted else "adapter_rejected"
        return ActionDecision(
            status=status,
            message=result.message,
            intent=intent,
            should_execute=True,
            action_confirmed=confirmed,
            result=result,
        )


def extract_action_intent(payload: str | dict[str, Any]) -> ActionIntent | None:
    data: Any
    raw_text: str | None = None
    if isinstance(payload, dict):
        data = payload
    else:
        raw_text = payload
        data = _extract_first_json_object(payload)
        if data is None:
            return None

    if "action_intent" in data:
        data = data["action_intent"]
    elif "action" in data and isinstance(data["action"], dict):
        data = data["action"]

    if not isinstance(data, dict):
        return None

    name = data.get("name") or data.get("action") or data.get("type")
    if not name:
        return None
    parameters = data.get("parameters") or data.get("params") or {}
    if not isinstance(parameters, dict):
        parameters = {}
    return ActionIntent(name=str(name), parameters=parameters, raw_text=raw_text)


def _extract_first_json_object(text: str) -> dict[str, Any] | None:
    decoder = json.JSONDecoder()
    candidates = [match.start() for match in re.finditer(r"\{", text)]
    for start in candidates:
        try:
            value, _end = decoder.raw_decode(text[start:])
        except json.JSONDecodeError:
            continue
        if isinstance(value, dict):
            return value
    return None
