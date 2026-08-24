from __future__ import annotations

from datetime import datetime

from .action_fsm import ActionIntent, ActionResult


class MockDogAdapter:
    def __init__(self) -> None:
        self.history: list[ActionIntent] = []

    def execute(self, intent: ActionIntent) -> ActionResult:
        self.history.append(intent)
        return ActionResult(
            accepted=True,
            action=intent.name,
            status="mock_executed",
            message=f"Mock adapter accepted {intent.name}.",
            details={
                "parameters": intent.parameters,
                "timestamp": datetime.now().astimezone().isoformat(),
            },
        )
