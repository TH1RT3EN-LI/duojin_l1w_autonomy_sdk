from __future__ import annotations

from collections import deque
from dataclasses import dataclass

from .action_fsm import ActionDecision


@dataclass(frozen=True)
class ConversationTurn:
    user: str
    assistant: str
    action: str = ""
    error: str = ""


class ConversationState:
    def __init__(self, max_turns: int = 6, max_field_chars: int = 240):
        self.max_turns = max(1, max_turns)
        self.max_field_chars = max(40, max_field_chars)
        self._turns: deque[ConversationTurn] = deque(maxlen=self.max_turns)

    def add_turn(
        self,
        user: str,
        assistant: str,
        decision: ActionDecision | None = None,
        error: str | None = None,
    ) -> None:
        action = ""
        if decision and decision.intent:
            action = f"{decision.status}:{decision.intent.name}"
            if decision.result:
                action += f"/{decision.result.status}"
        self._turns.append(
            ConversationTurn(
                user=_compact(user, self.max_field_chars),
                assistant=_compact(assistant, self.max_field_chars),
                action=_compact(action, self.max_field_chars),
                error=_compact(error or "", self.max_field_chars),
            )
        )

    def render_recent_summary(self) -> str:
        if not self._turns:
            return "No prior summary."
        lines: list[str] = []
        for idx, turn in enumerate(self._turns, start=1):
            parts = []
            if turn.user:
                parts.append(f"user={turn.user}")
            if turn.assistant:
                parts.append(f"assistant={turn.assistant}")
            if turn.action:
                parts.append(f"action={turn.action}")
            if turn.error:
                parts.append(f"error={turn.error}")
            if parts:
                lines.append(f"{idx}. " + "; ".join(parts))
        return "\n".join(lines) if lines else "No prior summary."


def _compact(text: str, max_chars: int) -> str:
    compacted = " ".join(str(text or "").split())
    if len(compacted) <= max_chars:
        return compacted
    return compacted[: max(0, max_chars - 3)].rstrip() + "..."
