from datetime import datetime, timezone
from pathlib import Path

import pytest
import yaml

from duojin_l1w_bringup.bundle_contract import resolve_active_map
from duojin_l1w_map_manager.bundle import BundleError
from duojin_l1w_map_manager.bundle import approve_bundle
from duojin_l1w_map_manager.bundle import create_bundle
from duojin_l1w_map_manager.bundle import set_active_bundle


def source_map(root: Path) -> tuple[Path, Path]:
    source = root / "source"
    source.mkdir()
    point_count = 1000
    point_records = "".join(
        f"{(index // 2) * 0.31:.2f} {(index % 2) * 0.31:.2f} 0 1\n"
        for index in range(point_count)
    )
    (source / "map.pcd").write_text(
        "# .PCD v0.7\n"
        "VERSION 0.7\n"
        "FIELDS x y z intensity\n"
        "SIZE 4 4 4 4\n"
        "TYPE F F F F\n"
        "COUNT 1 1 1 1\n"
        f"WIDTH {point_count}\n"
        "HEIGHT 1\n"
        f"POINTS {point_count}\n"
        "DATA ascii\n"
        + point_records,
        encoding="ascii",
    )
    pixels = bytes([254, 254, 0, 254])
    (source / "map.pgm").write_bytes(b"P5\n2 2\n255\n" + pixels)
    (source / "map.yaml").write_text(
        yaml.safe_dump(
            {
                "image": "map.pgm",
                "resolution": 0.05,
                "origin": [0.0, 0.0, 0.0],
                "negate": 0,
                "occupied_thresh": 0.65,
                "free_thresh": 0.196,
            }
        ),
        encoding="utf-8",
    )
    calibration = source / "sensors.yaml"
    calibration.write_text("lidar:\n  frame: front_lidar\n", encoding="utf-8")
    return source, calibration


def draft_bundle(tmp_path: Path) -> Path:
    source, calibration = source_map(tmp_path)
    return create_bundle(
        source_directory=source,
        bundle_root=tmp_path / "bundles",
        site="factory-a",
        map_id="map-001",
        calibration=calibration,
        robot_model="DuoJin L1W",
        mapping_software="robot_slam",
        mapping_version="0.0.1",
        height_min=-0.1,
        height_max=2.0,
        now=datetime(2026, 7, 30, tzinfo=timezone.utc),
    )


def test_resolves_both_inputs_from_the_same_approved_bundle(tmp_path: Path) -> None:
    bundle = draft_bundle(tmp_path)
    approve_bundle(bundle, "reviewer")
    active = set_active_bundle(bundle)

    result = resolve_active_map(active)

    assert result.bundle == bundle
    assert result.map_id == "map-001"
    assert result.localization_pcd == bundle / "localization/map.pcd"
    assert result.navigation_yaml == bundle / "navigation/map.yaml"


def test_rejects_draft_bundle(tmp_path: Path) -> None:
    bundle = draft_bundle(tmp_path)

    with pytest.raises(BundleError, match="not approved"):
        resolve_active_map(bundle)
