from __future__ import annotations

import hashlib
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path

from .retrieval import KnowledgeRef


def load_policy(path: str | Path) -> str:
    return Path(path).read_text(encoding="utf-8")


def hash_policy(policy_text: str) -> str:
    return hashlib.sha256(policy_text.encode("utf-8")).hexdigest()[:16]


@dataclass
class PromptContext:
    policy_text: str
    robot_state: str = "mock adapter active; real robot action API is not configured"
    recent_summary: str = "No prior summary."
    knowledge_refs: list[KnowledgeRef] = field(default_factory=list)

    @property
    def policy_hash(self) -> str:
        return hash_policy(self.policy_text)


class PromptBuilder:
    def __init__(self, policy_text: str):
        self.policy_text = policy_text

    def build(
        self,
        user_text: str,
        knowledge_refs: list[KnowledgeRef] | None = None,
        robot_state: str = "mock adapter active; real robot action API is not configured",
        recent_summary: str = "No prior summary.",
    ) -> PromptContext:
        return PromptContext(
            policy_text=self.policy_text,
            robot_state=robot_state,
            recent_summary=recent_summary,
            knowledge_refs=knowledge_refs or [],
        )

    def render_instructions(self, context: PromptContext) -> str:
        knowledge = "\n\n".join(
            f"[{ref.id}] {ref.path} :: {ref.title}\n{ref.content}" for ref in context.knowledge_refs
        )
        if not knowledge:
            knowledge = "No matching local knowledge snippets."

        return "\n\n".join(
            [
                "You are the M260C robot voice agent.",
                f"Current time: {datetime.now().astimezone().isoformat()}",
                "Fixed policy:",
                context.policy_text.strip(),
                "Robot state:",
                context.robot_state,
                "Recent conversation summary:",
                context.recent_summary,
                "Retrieved local knowledge:",
                knowledge,
                (
                    "In realtime voice mode, reply with only the concise natural-language sentence the user should "
                    "hear. Do not output Markdown, JSON, XML tags, code fences, or field names. The local program "
                    "will derive and log structured action intent from the user's transcript."
                ),
            ]
        )
