from datetime import datetime, timezone
from pathlib import Path

import pytest
import yaml

from duojin_l1w_map_manager.bundle import BundleError
from duojin_l1w_map_manager.bundle import approve_bundle
from duojin_l1w_map_manager.bundle import create_bundle
from duojin_l1w_map_manager.bundle import set_active_bundle
from duojin_l1w_map_manager.bundle import validate_bundle


def write_source(directory: Path) -> Path:
    directory.mkdir()
    point_count = 1000
    point_records = "".join(
        f"{(index // 2) * 0.31:.2f} {(index % 2) * 0.31:.2f} 0 1\n"
        for index in range(point_count)
    )
    (directory / "map.pcd").write_text(
        "# .PCD v0.7\n"
        "VERSION 0.7\n"
        "FIELDS x y z intensity\n"
        "SIZE 4 4 4 4\n"
        "TYPE F F F F\n"
        "COUNT 1 1 1 1\n"
        f"WIDTH {point_count}\n"
        "HEIGHT 1\n"
        "VIEWPOINT 0 0 0 1 0 0 0\n"
        f"POINTS {point_count}\n"
        "DATA ascii\n"
        + point_records,
        encoding="ascii",
    )
    pixels = bytes([254, 254, 254, 254, 254, 0, 0, 254, 254, 254, 254, 254])
    (directory / "map.pgm").write_bytes(
        b"P5\n# test map\n4 3\n255\n" + pixels
    )
    (directory / "map.yaml").write_text(
        yaml.safe_dump(
            {
                "image": "/legacy/location/map.pgm",
                "resolution": 0.05,
                "origin": [0.0, 0.0, 0.0],
                "negate": 0,
                "occupied_thresh": 0.65,
                "free_thresh": 0.196,
            },
            sort_keys=False,
        ),
        encoding="utf-8",
    )
    (directory / "map.txt").write_text("# path\n0 0 0\n", encoding="utf-8")
    calibration = directory / "sensors.yaml"
    calibration.write_text(
        "lidar_to_imu:\n  translation: [-0.011, -0.02329, 0.04412]\n",
        encoding="utf-8",
    )
    return calibration


def create_test_bundle(tmp_path: Path) -> Path:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    return create_bundle(
        source_directory=source,
        bundle_root=tmp_path / "bundles",
        site="factory-a",
        map_id="baseline-001",
        calibration=calibration,
        robot_model="DuoJin L1W",
        mapping_software="robot_slam",
        mapping_version="0.0.1",
        height_min=-0.1,
        height_max=2.0,
        now=datetime(2026, 7, 25, 0, 0, tzinfo=timezone.utc),
    )


def test_create_validate_approve_and_activate(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)

    manifest = validate_bundle(bundle)
    assert manifest["status"] == "draft"
    assert manifest["map_id"] == "baseline-001"
    assert manifest["geometry"]["width_cells"] == 4
    assert manifest["geometry"]["height_cells"] == 3
    assert manifest["geometry"]["width_m"] == pytest.approx(0.2)
    assert (bundle / "navigation/map.yaml").read_text(encoding="utf-8").startswith(
        "image: map.pgm"
    )
    assert (bundle / "routes/mapping_trajectory.txt").is_file()

    with pytest.raises(BundleError, match="not approved"):
        set_active_bundle(bundle)

    approved = approve_bundle(bundle, "operator@example.com")
    assert approved["status"] == "approved"
    assert approved["review"]["reviewer"] == "operator@example.com"

    active = set_active_bundle(bundle)
    assert active.is_symlink()
    assert active.resolve() == bundle
    assert validate_bundle(active, require_approved=True)["map_id"] == "baseline-001"


def test_checksum_tampering_is_rejected(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    (bundle / "localization/map.pcd").write_bytes(b"tampered")

    with pytest.raises(BundleError, match="size does not match|checksum"):
        validate_bundle(bundle)


def test_bundle_ids_are_immutable(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    source = tmp_path / "legacy"

    with pytest.raises(BundleError, match="already exists"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id=bundle.name,
            calibration=source / "sensors.yaml",
            robot_model="DuoJin L1W",
            mapping_software="robot_slam",
            mapping_version="0.0.1",
            height_min=-0.1,
            height_max=2.0,
        )


def test_artifact_path_traversal_is_rejected(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    manifest_path = bundle / "manifest.yaml"
    manifest = yaml.safe_load(manifest_path.read_text(encoding="utf-8"))
    manifest["artifacts"]["localization_pcd"]["path"] = "../outside.pcd"
    manifest_path.write_text(
        yaml.safe_dump(manifest, sort_keys=False),
        encoding="utf-8",
    )

    with pytest.raises(BundleError, match="escapes"):
        validate_bundle(bundle)


def test_approval_cannot_be_forged_by_status_only(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    manifest_path = bundle / "manifest.yaml"
    manifest = yaml.safe_load(manifest_path.read_text(encoding="utf-8"))
    manifest["status"] = "approved"
    manifest_path.write_text(yaml.safe_dump(manifest), encoding="utf-8")

    with pytest.raises(BundleError, match="no reviewer"):
        validate_bundle(bundle, require_approved=True)


def test_manifest_site_must_match_parent_directory(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    manifest_path = bundle / "manifest.yaml"
    manifest = yaml.safe_load(manifest_path.read_text(encoding="utf-8"))
    manifest["site"] = "other-site"
    manifest_path.write_text(yaml.safe_dump(manifest), encoding="utf-8")

    with pytest.raises(BundleError, match="does not match directory"):
        validate_bundle(bundle)


def test_activation_switch_is_atomic_and_requires_approved(tmp_path: Path) -> None:
    first = create_test_bundle(tmp_path)
    approve_bundle(first, "reviewer")
    set_active_bundle(first)

    source = tmp_path / "legacy"
    second = create_bundle(
        source_directory=source,
        bundle_root=tmp_path / "bundles",
        site="factory-a",
        map_id="baseline-002",
        calibration=source / "sensors.yaml",
        robot_model="DuoJin L1W",
        mapping_software="robot_slam",
        mapping_version="0.0.1",
        height_min=-0.1,
        height_max=2.0,
    )
    approve_bundle(second, "reviewer")
    active = set_active_bundle(second)
    assert active.resolve() == second


def test_create_rejects_truncated_or_single_class_pgm(tmp_path: Path) -> None:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    (source / "map.pgm").write_bytes(b"P5\n4 3\n255\n" + bytes(11))
    with pytest.raises(BundleError, match="payload size"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="bad-payload",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="robot_slam",
            mapping_version="0.0.1",
            height_min=-0.1,
            height_max=2.0,
        )

    (source / "map.pgm").write_bytes(b"P5\n4 3\n255\n" + bytes([254]) * 12)
    with pytest.raises(BundleError, match="both occupied and free"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="single-class",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="robot_slam",
            mapping_version="0.0.1",
            height_min=-0.1,
            height_max=2.0,
        )


def test_create_rejects_invalid_navigation_thresholds(tmp_path: Path) -> None:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    navigation_path = source / "map.yaml"
    navigation = yaml.safe_load(navigation_path.read_text(encoding="utf-8"))
    navigation["free_thresh"] = 0.8
    navigation_path.write_text(yaml.safe_dump(navigation), encoding="utf-8")

    with pytest.raises(BundleError, match="outside valid ranges"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="bad-thresholds",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="robot_slam",
            mapping_version="0.0.1",
            height_min=-0.1,
            height_max=2.0,
        )


def test_create_rejects_navigation_grid_outside_localization_pcd(
    tmp_path: Path,
) -> None:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    navigation_path = source / "map.yaml"
    navigation = yaml.safe_load(navigation_path.read_text(encoding="utf-8"))
    navigation["origin"] = [1000.0, 1000.0, 0.0]
    navigation_path.write_text(yaml.safe_dump(navigation), encoding="utf-8")

    with pytest.raises(BundleError, match="outside localization PCD"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="mismatched-formats",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="duojin_l1w_slam",
            mapping_version="0.1.0",
            height_min=-0.1,
            height_max=2.0,
        )


def test_manifest_origin_must_match_navigation_yaml(tmp_path: Path) -> None:
    bundle = create_test_bundle(tmp_path)
    manifest_path = bundle / "manifest.yaml"
    manifest = yaml.safe_load(manifest_path.read_text(encoding="utf-8"))
    manifest["geometry"]["origin"][0] += 1.0
    manifest_path.write_text(yaml.safe_dump(manifest), encoding="utf-8")

    with pytest.raises(BundleError, match="geometry does not match"):
        validate_bundle(bundle)


def test_create_rejects_map_below_localization_voxel_minimum(
    tmp_path: Path,
) -> None:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    (source / "map.pcd").write_text(
        "# .PCD v0.7\n"
        "FIELDS x y z intensity\n"
        "SIZE 4 4 4 4\n"
        "TYPE F F F F\n"
        "COUNT 1 1 1 1\n"
        "WIDTH 2\n"
        "HEIGHT 1\n"
        "POINTS 2\n"
        "DATA ascii\n"
        "0 0 0 1\n"
        "1 1 0 1\n",
        encoding="ascii",
    )

    with pytest.raises(BundleError, match="localization voxels"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="sparse-pcd",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="duojin_l1w_slam",
            mapping_version="0.1.0",
            height_min=-0.1,
            height_max=2.0,
        )


def test_create_rejects_truncated_binary_pcd(tmp_path: Path) -> None:
    source = tmp_path / "legacy"
    calibration = write_source(source)
    header = (
        "# .PCD v0.7\n"
        "FIELDS x y z intensity\n"
        "SIZE 4 4 4 4\n"
        "TYPE F F F F\n"
        "COUNT 1 1 1 1\n"
        "WIDTH 1000\n"
        "HEIGHT 1\n"
        "POINTS 1000\n"
        "DATA binary\n"
    ).encode("ascii")
    (source / "map.pcd").write_bytes(header + bytes(16))

    with pytest.raises(BundleError, match="binary payload size"):
        create_bundle(
            source_directory=source,
            bundle_root=tmp_path / "bundles",
            site="factory-a",
            map_id="truncated-pcd",
            calibration=calibration,
            robot_model="DuoJin L1W",
            mapping_software="duojin_l1w_slam",
            mapping_version="0.1.0",
            height_min=-0.1,
            height_max=2.0,
        )
