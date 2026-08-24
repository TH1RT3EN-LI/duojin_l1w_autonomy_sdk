"""Validated parameter overlay for the vendor Navigo stack."""

from copy import deepcopy
from typing import Any, Dict


def _replace_contracts(value: Any) -> None:
    if isinstance(value, dict):
        for key, child in value.items():
            if key == "use_sim_time":
                value[key] = False
            elif key == "odom_topic":
                value[key] = "/state/odom"
            else:
                _replace_contracts(child)
    elif isinstance(value, list):
        for child in value:
            _replace_contracts(child)


def l1w_navigation_parameters(source: Dict[str, Any]) -> Dict[str, Any]:
    """Return a defensive, real-robot parameter set or raise on schema drift."""
    output = deepcopy(source)
    _replace_contracts(output)

    try:
        controller = output["controller_server"]["ros__parameters"]
        follow_path = controller["FollowPath"]
        optimizer = output["velocity_optimizer"]["ros__parameters"]
        local_costmap = output["local_costmap"]["local_costmap"]["ros__parameters"]
        global_costmap = output["global_costmap"]["global_costmap"]["ros__parameters"]
        planner = output["planner_server"]["ros__parameters"]
        behavior = output["behavior_server"]["ros__parameters"]
        waypoint_follower = output["waypoint_follower"]["ros__parameters"]
        progress_checker = controller["progress_checker"]
        goal_checker = controller["general_goal_checker"]
        local_inflation = local_costmap["inflation_layer"]
        obstacle_layer = local_costmap["obstacle_layer"]
        scan_source = obstacle_layer["scan"]
        global_inflation = global_costmap["inflation_layer"]
        static_layer = global_costmap["static_layer"]
        global_obstacle_layer = global_costmap.setdefault("obstacle_layer", {})
        grid_planner = planner["GridBased"]
        cost_critic = follow_path["CostCritic"]
        path_angle_critic = follow_path["PathAngleCritic"]
        prefer_forward_critic = follow_path["PreferForwardCritic"]
    except (KeyError, TypeError) as error:
        raise ValueError(
            f"vendor navigation parameter schema is incompatible: {error}"
        ) from error

    controller["controller_frequency"] = 20.0
    follow_path.update(
        {
            "motion_model": "Omni",
            "vx_max": 0.60,
            "vx_min": -0.25,
            "vy_max": 0.25,
            "wz_max": 0.60,
            "ax_max": 0.80,
            "ax_min": -0.80,
            "ay_max": 0.60,
            "az_max": 1.00,
            "vx_std": 0.15,
            "vy_std": 0.12,
            "wz_std": 0.25,
            "prune_distance": 1.5,
            "visualize": False,
            "visualize_all_sampled_traj": False,
            "visualize_optimized_traj": False,
        }
    )
    progress_checker.update(
        {
            "required_movement_radius": 0.20,
            "movement_time_allowance": 15.0,
        }
    )
    goal_checker.update(
        {
            "xy_goal_tolerance": 0.20,
            "yaw_goal_tolerance": 0.20,
        }
    )
    cost_critic["consider_footprint"] = True
    path_angle_critic["forward_preference"] = False
    prefer_forward_critic["enabled"] = False

    optimizer.update(
        {
            "smoothing_frequency": 20.0,
            "feedback": "CLOSED_LOOP",
            "max_velocity": [0.60, 0.25, 0.60],
            "min_velocity": [-0.25, -0.25, -0.60],
            "velocity_timeout": 0.25,
            "max_accel": [0.80, 0.60, 1.00],
            "max_decel": [-0.80, -0.60, -1.00],
        }
    )
    local_costmap.update(
        {
            "global_frame": "odom",
            "update_frequency": 10.0,
            "publish_frequency": 5.0,
            "width": 10,
            "height": 10,
            "footprint_padding": 0.05,
            "always_send_full_costmap": False,
        }
    )
    local_inflation.update(
        {
            "inflation_radius": 0.55,
            "cost_scaling_factor": 2.5,
        }
    )
    obstacle_layer.update(
        {
            "enabled": True,
            "footprint_clearing_enabled": True,
            "observation_persistence": 0.20,
            "observation_sources": "scan",
        }
    )
    scan_source.update(
        {
            "topic": "/laser_scan",
            "data_type": "LaserScan",
            "clearing": True,
            "marking": True,
            "inf_is_valid": True,
            "raytrace_min_range": 0.0,
            "raytrace_max_range": 8.5,
            "obstacle_min_range": 0.20,
            "obstacle_max_range": 8.0,
        }
    )
    if scan_source["raytrace_max_range"] <= scan_source["obstacle_max_range"]:
        raise ValueError(
            "raytrace_max_range must exceed obstacle_max_range "
            "to prevent persistent ghost obstacles"
        )

    global_costmap.update(
        {
            "global_frame": "map",
            "update_frequency": 2.0,
            "publish_frequency": 1.0,
            "track_unknown_space": True,
            "footprint_padding": 0.05,
            "always_send_full_costmap": False,
            "plugins": ["static_layer", "obstacle_layer", "inflation_layer"],
        }
    )
    static_layer["map_subscribe_transient_local"] = True
    global_obstacle_layer.update(
        {
            "plugin": "navigo_costmap_2d::ObstacleLayer",
            "enabled": True,
            "footprint_clearing_enabled": True,
            "observation_persistence": 0.20,
            "observation_sources": "scan",
            "scan": {
                "topic": "/laser_scan",
                "data_type": "LaserScan",
                "clearing": True,
                "marking": True,
                "inf_is_valid": True,
                "raytrace_min_range": 0.0,
                "raytrace_max_range": 8.5,
                "obstacle_min_range": 0.20,
                "obstacle_max_range": 8.0,
            },
        }
    )
    global_inflation.update(
        {
            "inflation_radius": 0.45,
            "cost_scaling_factor": 3.0,
        }
    )

    planner["expected_planner_frequency"] = 5.0
    grid_planner.update(
        {
            "tolerance": 0.25,
            "use_astar": True,
            "allow_unknown": False,
        }
    )
    behavior.update(
        {
            "max_rotational_vel": 0.60,
            "min_rotational_vel": 0.20,
            "rotational_acc_lim": 1.00,
        }
    )
    waypoint_follower["stop_on_failure"] = True
    return output
