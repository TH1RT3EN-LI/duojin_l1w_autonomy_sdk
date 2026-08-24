"""Launch the supported L1W LiDAR-inertial mapping configuration."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.conditions import IfCondition
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    package_share = Path(get_package_share_directory("duojin_l1w_slam"))
    vendor_share = Path(get_package_share_directory("robot_slam"))
    loop_closure_share = Path(
        get_package_share_directory("duojin_l1w_loop_closure")
    )

    params_file = LaunchConfiguration("params_file")
    rviz = LaunchConfiguration("rviz")
    loop_closure = LaunchConfiguration("loop_closure")
    loop_output_pcd = LaunchConfiguration("loop_output_pcd")

    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "params_file",
                default_value=str(package_share / "config" / "slam.yaml"),
            ),
            DeclareLaunchArgument("rviz", default_value="false"),
            DeclareLaunchArgument("loop_closure", default_value="true"),
            DeclareLaunchArgument(
                "loop_output_pcd",
                default_value="",
                description="Session-specific corrected PCD staging path",
            ),
            Node(
                package="robot_slam",
                executable="mapping",
                name="laser_mapping",
                output="screen",
                parameters=[params_file],
            ),
            Node(
                package="duojin_l1w_loop_closure",
                executable="loop_closure_node",
                name="l1w_loop_closure",
                output="screen",
                parameters=[
                    str(
                        loop_closure_share
                        / "config"
                        / "loop_closure.yaml"
                    ),
                    {"output_pcd": loop_output_pcd},
                ],
                condition=IfCondition(loop_closure),
            ),
            Node(
                package="duojin_l1w_remote_bridge",
                executable="l1w-remote-ros-bridge",
                name="l1w_remote_ros_bridge",
                output="screen",
                parameters=[{"workflow_mode": "mapping"}],
            ),
            Node(
                package="rviz2",
                executable="rviz2",
                arguments=["-d", str(vendor_share / "rviz" / "mapping.rviz")],
                condition=IfCondition(rviz),
                output="screen",
            ),
        ]
    )
