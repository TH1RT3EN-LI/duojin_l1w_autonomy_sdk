"""Resolve one approved map bundle into localization and navigation inputs."""

from __future__ import annotations

from dataclasses import dataclass
from pathlib import Path

from duojin_l1w_map_manager.bundle import BundleError
from duojin_l1w_map_manager.bundle import validate_bundle


@dataclass(frozen=True)
class ActiveMap:
    bundle: Path
    map_id: str
    site: str
    localization_pcd: Path
    navigation_yaml: Path


def resolve_active_map(bundle_path: str | Path) -> ActiveMap:
    """Return canonical paths only when the complete bundle is approved."""
    requested = Path(bundle_path).expanduser()
    if not requested.exists() and not requested.is_symlink():
        raise BundleError(f"map bundle does not exist: {requested}")
    bundle = requested.resolve()
    manifest = validate_bundle(bundle, require_approved=True)
    artifacts = manifest["artifacts"]
    localization_pcd = (
        bundle / artifacts["localization_pcd"]["path"]
    ).resolve()
    navigation_yaml = (
        bundle / artifacts["navigation_yaml"]["path"]
    ).resolve()
    for path in (localization_pcd, navigation_yaml):
        try:
            path.relative_to(bundle)
        except ValueError as error:
            raise BundleError(f"map artifact escapes approved bundle: {path}") from error
        if not path.is_file():
            raise BundleError(f"map artifact is missing: {path}")
    return ActiveMap(
        bundle=bundle,
        map_id=manifest["map_id"],
        site=manifest["site"],
        localization_pcd=localization_pcd,
        navigation_yaml=navigation_yaml,
    )

