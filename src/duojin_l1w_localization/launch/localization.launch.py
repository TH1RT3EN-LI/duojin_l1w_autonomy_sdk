"""Launch vendor localization behind the L1W frame and topic contract."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    package_share = Path(get_package_share_directory("duojin_l1w_localization"))
    default_parameters = str(package_share / "config" / "localization.yaml")
    parameters = LaunchConfiguration("params_file")

    return LaunchDescription(
        [
            DeclareLaunchArgument("params_file", default_value=default_parameters),
            Node(
                package="localization",
                executable="localization_node",
                name="localization",
                output="screen",
                parameters=[parameters],
            ),
            Node(
                package="duojin_l1w_localization",
                executable="map_odom_corrector",
                name="map_odom_corrector",
                output="screen",
                parameters=[parameters],
            ),
        ]
    )
