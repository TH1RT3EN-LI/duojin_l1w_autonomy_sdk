"""Launch the single-owner L1W SDK robot agent."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    package_share = Path(get_package_share_directory("duojin_l1w_motion"))
    default_parameters = str(package_share / "config" / "robot_agent.yaml")
    parameters = LaunchConfiguration("params_file")

    return LaunchDescription(
        [
            DeclareLaunchArgument("params_file", default_value=default_parameters),
            Node(
                package="duojin_l1w_motion",
                executable="l1w_robot_agent",
                name="l1w_robot_agent",
                output="screen",
                parameters=[parameters],
            ),
        ]
    )
