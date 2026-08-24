import pytest

from duojin_l1w_navigation.parameter_overlay import l1w_navigation_parameters


def sample():
    follow_path = {
        "motion_model": "DiffDrive",
        "vx_max": 9.0,
        "CostCritic": {"consider_footprint": False},
        "PathAngleCritic": {"forward_preference": True},
        "PreferForwardCritic": {"enabled": True},
    }
    return {
        "bt_navigator": {
            "ros__parameters": {
                "use_sim_time": True,
                "odom_topic": "/odom/mujoco_odom",
            }
        },
        "controller_server": {
            "ros__parameters": {
                "use_sim_time": True,
                "odom_topic": "/odom/mujoco_odom",
                "FollowPath": follow_path,
                "progress_checker": {},
                "general_goal_checker": {},
            }
        },
        "velocity_optimizer": {"ros__parameters": {}},
        "local_costmap": {
            "local_costmap": {
                "ros__parameters": {
                    "global_frame": "bad",
                    "inflation_layer": {},
                    "obstacle_layer": {"scan": {}},
                }
            }
        },
        "global_costmap": {
            "global_costmap": {
                "ros__parameters": {
                    "global_frame": "bad",
                    "inflation_layer": {},
                    "static_layer": {},
                }
            }
        },
        "planner_server": {
            "ros__parameters": {
                "GridBased": {},
            }
        },
        "behavior_server": {
            "ros__parameters": {},
        },
        "waypoint_follower": {
            "ros__parameters": {
                "stop_on_failure": False,
            }
        },
    }


def test_overlay_enforces_real_robot_contract_without_mutating_source():
    source = sample()
    output = l1w_navigation_parameters(source)
    assert source["controller_server"]["ros__parameters"]["FollowPath"][
        "motion_model"
    ] == "DiffDrive"
    assert output["bt_navigator"]["ros__parameters"]["use_sim_time"] is False
    assert (
        output["controller_server"]["ros__parameters"]["odom_topic"]
        == "/state/odom"
    )
    follow_path = output["controller_server"]["ros__parameters"]["FollowPath"]
    assert follow_path["motion_model"] == "Omni"
    assert follow_path["vx_max"] == 0.60
    assert output["velocity_optimizer"]["ros__parameters"]["velocity_timeout"] == 0.25
    assert output["local_costmap"]["local_costmap"]["ros__parameters"][
        "global_frame"
    ] == "odom"
    assert output["local_costmap"]["local_costmap"]["ros__parameters"][
        "inflation_layer"
    ]["inflation_radius"] == 0.55
    scan = output["local_costmap"]["local_costmap"]["ros__parameters"][
        "obstacle_layer"
    ]["scan"]
    assert scan["topic"] == "/laser_scan"
    assert scan["inf_is_valid"] is True
    assert scan["raytrace_max_range"] == 8.5
    assert scan["obstacle_min_range"] == 0.20
    assert scan["obstacle_max_range"] == 8.0
    assert scan["raytrace_max_range"] > scan["obstacle_max_range"]
    local_parameters = output["local_costmap"]["local_costmap"]["ros__parameters"]
    global_parameters = output["global_costmap"]["global_costmap"][
        "ros__parameters"
    ]
    assert local_parameters["footprint_padding"] == 0.05
    assert local_parameters["always_send_full_costmap"] is False
    assert global_parameters["always_send_full_costmap"] is False
    assert global_parameters["static_layer"]["map_subscribe_transient_local"] is True
    assert global_parameters["plugins"] == [
        "static_layer",
        "obstacle_layer",
        "inflation_layer",
    ]
    global_scan = global_parameters["obstacle_layer"]["scan"]
    assert global_scan["topic"] == "/laser_scan"
    assert global_scan["inf_is_valid"] is True
    assert global_scan["obstacle_min_range"] == scan["obstacle_min_range"]
    assert global_scan["obstacle_max_range"] == scan["obstacle_max_range"]
    assert global_scan["raytrace_max_range"] > global_scan["obstacle_max_range"]
    assert output["planner_server"]["ros__parameters"]["GridBased"][
        "allow_unknown"
    ] is False
    assert follow_path["CostCritic"]["consider_footprint"] is True
    assert follow_path["PreferForwardCritic"]["enabled"] is False
    assert output["waypoint_follower"]["ros__parameters"][
        "stop_on_failure"
    ] is True


def test_overlay_rejects_vendor_schema_without_named_scan_source():
    source = sample()
    del source["local_costmap"]["local_costmap"]["ros__parameters"][
        "obstacle_layer"
    ]["scan"]

    with pytest.raises(ValueError, match="schema is incompatible"):
        l1w_navigation_parameters(source)


def test_overlay_rejects_unknown_vendor_schema():
    with pytest.raises(ValueError, match="schema is incompatible"):
        l1w_navigation_parameters({})
