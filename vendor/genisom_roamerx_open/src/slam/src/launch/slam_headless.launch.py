import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    package_directory = get_package_share_directory("robot_slam")
    parameter_file = os.path.join(package_directory, "config", "config.yaml")

    return LaunchDescription([
        Node(
            package="robot_slam",
            executable="mapping",
            name="laser_mapping",
            output="screen",
            parameters=[parameter_file],
        )
    ])
