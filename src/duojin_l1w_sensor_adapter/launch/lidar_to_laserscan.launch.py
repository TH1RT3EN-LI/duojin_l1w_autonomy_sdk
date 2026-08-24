"""Launch the L1W navigation obstacle projection."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    package_share = Path(get_package_share_directory("duojin_l1w_sensor_adapter"))
    parameters = str(package_share / "config" / "lidar_to_laserscan.yaml")

    input_cloud = LaunchConfiguration("input_cloud")
    output_scan = LaunchConfiguration("output_scan")
    target_frame = LaunchConfiguration("target_frame")

    return LaunchDescription(
        [
            DeclareLaunchArgument("input_cloud", default_value="/front_lidar"),
            DeclareLaunchArgument("output_scan", default_value="/laser_scan"),
            DeclareLaunchArgument("target_frame", default_value="base_link"),
            Node(
                package="pointcloud_to_laserscan",
                executable="pointcloud_to_laserscan_node",
                name="lidar_to_laserscan",
                output="screen",
                parameters=[parameters, {"target_frame": target_frame}],
                remappings=[
                    ("cloud_in", input_cloud),
                    ("scan", output_scan),
                ],
            ),
        ]
    )
