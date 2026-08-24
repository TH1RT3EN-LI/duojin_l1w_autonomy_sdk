from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    parameters = str(
        Path(get_package_share_directory("duojin_l1w_safety"))
        / "config"
        / "safety.yaml"
    )
    return LaunchDescription(
        [
            Node(
                package="duojin_l1w_safety",
                executable="safety_supervisor",
                parameters=[parameters],
                output="screen",
            )
        ]
    )
