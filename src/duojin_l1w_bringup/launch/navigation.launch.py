"""Start localization and navigation from one approved immutable map bundle."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument,
    EmitEvent,
    IncludeLaunchDescription,
    LogInfo,
    OpaqueFunction,
    RegisterEventHandler,
)
from launch.conditions import IfCondition
from launch.event_handlers import OnProcessExit
from launch.events import Shutdown
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node

from duojin_l1w_bringup.bundle_contract import resolve_active_map


def _include(package: str, launch_file: str, *, condition=None, arguments=None):
    source = Path(get_package_share_directory(package)) / "launch" / launch_file
    return IncludeLaunchDescription(
        PythonLaunchDescriptionSource(str(source)),
        condition=condition,
        launch_arguments=(arguments or {}).items(),
    )


def _launch_stack(context):
    requested_bundle = LaunchConfiguration("map_bundle").perform(context)
    try:
        active_map = resolve_active_map(requested_bundle)
    except Exception as error:
        return [
            LogInfo(msg=f"Approved map bundle validation failed: {error}"),
            EmitEvent(event=Shutdown(reason=str(error))),
        ]

    start_robot_agent = IfCondition(LaunchConfiguration("start_robot_agent"))
    start_sensor_adapter = IfCondition(
        LaunchConfiguration("start_sensor_adapter")
    )
    start_localization = IfCondition(LaunchConfiguration("start_localization"))
    start_safety = IfCondition(LaunchConfiguration("start_safety"))
    start_navigation = IfCondition(LaunchConfiguration("start_navigation"))

    robot_agent = _include(
        "duojin_l1w_motion",
        "robot_agent.launch.py",
        condition=start_robot_agent,
    )
    sensor_adapter = _include(
        "duojin_l1w_sensor_adapter",
        "lidar_to_laserscan.launch.py",
        condition=start_sensor_adapter,
    )
    localization = _include(
        "duojin_l1w_localization",
        "localization.launch.py",
        condition=start_localization,
    )
    safety = _include(
        "duojin_l1w_safety",
        "safety.launch.py",
        condition=start_safety,
    )
    navigation = _include(
        "duojin_l1w_navigation",
        "navigation.launch.py",
        condition=start_navigation,
        arguments={"map": str(active_map.navigation_yaml)},
    )
    loader = Node(
        package="duojin_l1w_bringup",
        executable="l1w-map-loader",
        name="l1w_map_loader",
        output="screen",
        parameters=[
            {
                "pcd_path": str(active_map.localization_pcd),
                "service_timeout": LaunchConfiguration("service_timeout"),
                "response_timeout": LaunchConfiguration("response_timeout"),
                "tracking_timeout": LaunchConfiguration("tracking_timeout"),
            }
        ],
    )
    remote_bridge = Node(
        package="duojin_l1w_remote_bridge",
        executable="l1w-remote-ros-bridge",
        name="l1w_remote_ros_bridge",
        output="screen",
        parameters=[{"workflow_mode": "navigation"}],
    )

    def loader_exited(event, _context):
        if event.returncode != 0:
            return [
                EmitEvent(
                    event=Shutdown(
                        reason=f"map loading/localization failed with "
                        f"exit code {event.returncode}"
                    )
                )
            ]
        return [
            LogInfo(
                msg="Localization is tracking; starting safety and navigation"
            ),
            safety,
            navigation,
        ]

    return [
        LogInfo(
            msg=(
                f"Approved map: {active_map.site}/{active_map.map_id} "
                f"({active_map.bundle})"
            )
        ),
        robot_agent,
        sensor_adapter,
        localization,
        remote_bridge,
        loader,
        RegisterEventHandler(
            OnProcessExit(target_action=loader, on_exit=loader_exited)
        ),
    ]


def generate_launch_description() -> LaunchDescription:
    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "map_bundle",
                description="Approved bundle directory or site's current symlink",
            ),
            DeclareLaunchArgument("start_robot_agent", default_value="true"),
            DeclareLaunchArgument("start_sensor_adapter", default_value="true"),
            DeclareLaunchArgument("start_localization", default_value="true"),
            DeclareLaunchArgument("start_safety", default_value="true"),
            DeclareLaunchArgument("start_navigation", default_value="true"),
            DeclareLaunchArgument("service_timeout", default_value="30.0"),
            DeclareLaunchArgument("response_timeout", default_value="90.0"),
            DeclareLaunchArgument("tracking_timeout", default_value="60.0"),
            OpaqueFunction(function=_launch_stack),
        ]
    )
