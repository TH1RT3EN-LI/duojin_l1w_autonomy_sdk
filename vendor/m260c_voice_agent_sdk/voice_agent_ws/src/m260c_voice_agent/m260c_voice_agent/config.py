from __future__ import annotations

import json
from pathlib import Path
from typing import Any, Mapping


def default_workspace() -> Path:
    return Path(__file__).resolve().parents[3]


def resolve_workspace(path: str | Path | None = None) -> Path:
    return Path(path).expanduser().resolve() if path else default_workspace()


def load_json(path: str | Path) -> dict[str, Any]:
    with Path(path).open("r", encoding="utf-8") as handle:
        data = json.load(handle)
    if not isinstance(data, dict):
        raise ValueError(f"Expected object at {path}")
    return data


def load_config_set(
    workspace: str | Path | None = None,
    overrides: Mapping[str, str | Path] | None = None,
) -> dict[str, dict[str, Any]]:
    ws = resolve_workspace(workspace)
    config_dir = ws / "config"
    configs = {
        "model": load_json(config_dir / "model.json"),
        "audio": load_json(config_dir / "audio.json"),
        "actions": load_json(config_dir / "actions.json"),
        "knowledge": load_json(config_dir / "knowledge.json"),
        "vision": load_json(config_dir / "vision.json"),
    }
    for name, override in (overrides or {}).items():
        if name not in configs:
            raise ValueError(f"Unsupported config override: {name}")
        override_path = Path(override).expanduser()
        if not override_path.is_absolute():
            override_path = config_dir / override_path
        configs[name] = deep_merge(configs[name], load_json(override_path))
    return configs


def deep_merge(base: Mapping[str, Any], overlay: Mapping[str, Any]) -> dict[str, Any]:
    merged: dict[str, Any] = dict(base)
    for key, value in overlay.items():
        current = merged.get(key)
        if isinstance(current, Mapping) and isinstance(value, Mapping):
            merged[key] = deep_merge(current, value)
        else:
            merged[key] = value
    return merged


def resolve_under(base: Path, value: str | Path) -> Path:
    path = Path(value).expanduser()
    return path if path.is_absolute() else base / path


def deep_get(mapping: Mapping[str, Any], dotted_key: str, default: Any = None) -> Any:
    current: Any = mapping
    for part in dotted_key.split("."):
        if not isinstance(current, Mapping) or part not in current:
            return default
        current = current[part]
    return current
