"""Verify that a mapping save replaced every required robot-side artifact."""

from __future__ import annotations

from pathlib import Path


REQUIRED_MAP_ARTIFACTS = ("map.pcd", "map.pgm", "map.yaml", "map.txt")
ArtifactSignature = tuple[int, int] | None


def artifact_signatures(directory: Path) -> dict[str, ArtifactSignature]:
    signatures: dict[str, ArtifactSignature] = {}
    for name in REQUIRED_MAP_ARTIFACTS:
        path = directory / name
        try:
            stat = path.stat()
        except OSError:
            signatures[name] = None
        else:
            signatures[name] = (stat.st_mtime_ns, stat.st_size)
    return signatures


def completed_map_save(
    directory: Path,
    previous: dict[str, ArtifactSignature],
) -> bool:
    current = artifact_signatures(directory)
    return all(
        current[name] is not None
        and current[name][1] > 0
        and current[name] != previous.get(name)
        for name in REQUIRED_MAP_ARTIFACTS
    )
