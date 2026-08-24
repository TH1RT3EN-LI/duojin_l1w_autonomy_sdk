from __future__ import annotations

import os
from dataclasses import dataclass
from pathlib import Path
from typing import Mapping


class CredentialError(RuntimeError):
    pass


@dataclass(frozen=True)
class DashScopeCredentials:
    api_key: str
    workspace_id: str | None = None
    region: str = "cn-beijing"


def find_repo_root(start: str | Path | None = None) -> Path:
    current = Path(start or Path.cwd()).expanduser().resolve()
    if current.is_file():
        current = current.parent
    for candidate in (current, *current.parents):
        if (candidate / "api_key.example").exists() or (candidate / ".git").exists():
            return candidate
    return current


def parse_key_file(path: str | Path) -> dict[str, str]:
    values: dict[str, str] = {}
    key_path = Path(path)
    if not key_path.exists():
        return values
    for raw_line in key_path.read_text(encoding="utf-8").splitlines():
        line = raw_line.strip()
        if not line or line.startswith("#"):
            continue
        if line.startswith("export "):
            line = line[len("export ") :].strip()
        if "=" not in line:
            continue
        key, value = line.split("=", 1)
        key = key.strip()
        value = value.strip().strip("\"'")
        if key:
            values[key] = value
    return values


def load_credentials(
    env: Mapping[str, str] | None = None,
    key_file: str | Path | None = None,
    search_start: str | Path | None = None,
) -> DashScopeCredentials:
    env_map = dict(env or os.environ)
    repo_root = find_repo_root(search_start)
    key_path = Path(key_file).expanduser().resolve() if key_file else repo_root / "api_key"
    file_values = parse_key_file(key_path)

    api_key = env_map.get("DASHSCOPE_API_KEY") or file_values.get("DASHSCOPE_API_KEY")
    workspace_id = env_map.get("DASHSCOPE_WORKSPACE_ID") or file_values.get("DASHSCOPE_WORKSPACE_ID")
    region = env_map.get("DASHSCOPE_REGION") or file_values.get("DASHSCOPE_REGION") or "cn-beijing"

    if not api_key:
        raise CredentialError(
            "DASHSCOPE_API_KEY is not set and no usable key was found in "
            f"{key_path}. Copy api_key.example to api_key or export DASHSCOPE_API_KEY."
        )

    return DashScopeCredentials(api_key=api_key, workspace_id=workspace_id or None, region=region)
