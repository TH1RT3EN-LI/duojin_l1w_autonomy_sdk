#!/usr/bin/env python3
from __future__ import annotations

import argparse
import copy
import json
import shutil
from datetime import datetime
from pathlib import Path
from typing import Any


def deep_merge(base: dict[str, Any], patch: dict[str, Any]) -> dict[str, Any]:
    result = copy.deepcopy(base)
    for key, value in patch.items():
        if isinstance(value, dict) and isinstance(result.get(key), dict):
            result[key] = deep_merge(result[key], value)
        else:
            result[key] = copy.deepcopy(value)
    return result


def load_json(path: Path) -> dict[str, Any]:
    with path.open("r", encoding="utf-8") as handle:
        return json.load(handle)


def main() -> int:
    script_dir = Path(__file__).resolve().parent
    workspace = script_dir.parent
    parser = argparse.ArgumentParser(description="Apply a versioned M260C audio profile to config/audio.json.")
    parser.add_argument("profile", nargs="?", help="Profile name from config/audio_profiles.json.")
    parser.add_argument("--list", action="store_true", help="List available profiles.")
    parser.add_argument("--profiles", default=str(workspace / "config" / "audio_profiles.json"))
    parser.add_argument("--audio", default=str(workspace / "config" / "audio.json"))
    parser.add_argument("--dry-run", action="store_true", help="Print the merged config without writing.")
    parser.add_argument("--no-backup", action="store_true", help="Do not create audio.json.bak.TIMESTAMP.")
    args = parser.parse_args()

    profiles_path = Path(args.profiles)
    audio_path = Path(args.audio)
    profiles = load_json(profiles_path)

    if args.list:
        for name, profile in profiles.items():
            print(f"{name}: {profile.get('description', '')}")
        return 0

    if not args.profile:
        parser.error("profile is required unless --list is used")
    if args.profile not in profiles:
        available = ", ".join(sorted(profiles))
        raise SystemExit(f"Unknown profile '{args.profile}'. Available: {available}")

    current = load_json(audio_path)
    patch = profiles[args.profile].get("audio", {})
    merged = deep_merge(current, patch)

    if args.dry_run:
        print(json.dumps(merged, ensure_ascii=False, indent=2))
        return 0

    if not args.no_backup:
        stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
        backup = audio_path.with_name(f"{audio_path.name}.bak.{stamp}")
        shutil.copy2(audio_path, backup)
        print(f"Backup: {backup}")

    with audio_path.open("w", encoding="utf-8") as handle:
        json.dump(merged, handle, ensure_ascii=False, indent=2)
        handle.write("\n")
    print(f"Applied profile '{args.profile}' to {audio_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
