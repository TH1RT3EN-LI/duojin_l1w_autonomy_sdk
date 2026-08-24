"""Contract tests for the L1W LaserScan projection."""

from pathlib import Path

import yaml


PACKAGE_ROOT = Path(__file__).parents[1]


def load_parameters() -> dict:
    config = PACKAGE_ROOT / "config" / "lidar_to_laserscan.yaml"
    document = yaml.safe_load(config.read_text(encoding="utf-8"))
    return document["lidar_to_laserscan"]["ros__parameters"]


def test_projection_matches_navigation_topic_and_frame_contract() -> None:
    launch_text = (
        PACKAGE_ROOT / "launch" / "lidar_to_laserscan.launch.py"
    ).read_text(encoding="utf-8")
    parameters = load_parameters()

    assert 'default_value="/front_lidar"' in launch_text
    assert 'default_value="/laser_scan"' in launch_text
    assert parameters["target_frame"] == "base_link"


def test_projection_limits_are_ordered_and_cover_navigation_range() -> None:
    parameters = load_parameters()

    assert parameters["min_height"] < parameters["max_height"]
    assert parameters["angle_min"] < parameters["angle_max"]
    assert 0.0 < parameters["range_min"] <= 0.2
    assert parameters["range_max"] == 8.5
    assert parameters["scan_time"] > 0.0
    assert 0.0 < parameters["transform_tolerance"] <= 0.1
    assert parameters["queue_size"] == 1
    assert parameters["use_inf"] is True
