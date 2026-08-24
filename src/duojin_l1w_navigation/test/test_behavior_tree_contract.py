"""Contract for conservative real-robot navigation recoveries."""

from pathlib import Path
import xml.etree.ElementTree as ET


TREE = (
    Path(__file__).resolve().parents[3]
    / "vendor"
    / "genisom_roamerx_open"
    / "src"
    / "navigation"
    / "src"
    / "navigo_bt_navigator"
    / "behavior_trees"
    / "navigate_to_pose_w_replanning_and_recovery.xml"
)
THROUGH_POSES_TREE = (
    TREE.parent / "navigate_through_poses_w_replanning_and_recovery.xml"
)


def test_recovery_actions_prioritize_waiting_over_body_motion() -> None:
    root = ET.parse(TREE).getroot()
    recovery = root.find(".//RecoveryNode[@name='NavigateRecovery']")
    assert recovery is not None
    assert recovery.attrib["number_of_retries"] == "4"

    actions = root.find(".//RoundRobin[@name='RecoveryActions']")
    assert actions is not None
    assert [child.tag for child in actions] == [
        "Sequence",
        "Wait",
        "BackUp",
        "Spin",
    ]

    wait = actions.find("Wait")
    backup = actions.find("BackUp")
    spin = actions.find("Spin")
    assert wait is not None and float(wait.attrib["wait_duration"]) <= 2.0
    assert backup is not None and float(backup.attrib["backup_dist"]) <= 0.15
    assert spin is not None and float(spin.attrib["spin_dist"]) <= 0.52


def test_through_poses_tree_preserves_waypoint_accuracy_and_safe_recovery() -> None:
    root = ET.parse(THROUGH_POSES_TREE).getroot()
    recovery = root.find(".//RecoveryNode[@name='NavigateRecovery']")
    rate = root.find(".//RateController")
    remove_passed = root.find(".//RemovePassedGoals")
    actions = root.find(".//RoundRobin[@name='RecoveryActions']")

    assert recovery is not None
    assert recovery.attrib["number_of_retries"] == "4"
    assert rate is not None and float(rate.attrib["hz"]) >= 1.0
    assert remove_passed is not None
    assert float(remove_passed.attrib["radius"]) <= 0.30
    assert actions is not None
    assert [child.tag for child in actions] == [
        "Sequence",
        "Wait",
        "BackUp",
        "Spin",
    ]
