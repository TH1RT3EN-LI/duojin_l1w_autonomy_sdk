"""Launch the L1W mapping loop-closure backend."""

from pathlib import Path

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    package_share = Path(
        get_package_share_directory("duojin_l1w_loop_closure")
    )
    default_parameters = str(package_share / "config" / "loop_closure.yaml")
    parameters = LaunchConfiguration("parameters")
    output_pcd = LaunchConfiguration("output_pcd")

    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "parameters",
                default_value=default_parameters,
                description="Loop-closure parameter file",
            ),
            DeclareLaunchArgument(
                "output_pcd",
                default_value="",
                description="Session-specific corrected PCD staging path",
            ),
            Node(
                package="duojin_l1w_loop_closure",
                executable="loop_closure_node",
                name="l1w_loop_closure",
                output="screen",
                parameters=[parameters, {"output_pcd": output_pcd}],
            ),
        ]
    )
