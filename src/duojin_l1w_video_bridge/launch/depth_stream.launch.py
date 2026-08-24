"""Serve D435i RGB, depth, infrared and point-cloud MJPEG streams."""

from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node


def generate_launch_description() -> LaunchDescription:
    return LaunchDescription(
        [
            DeclareLaunchArgument(
                "depth_topic",
                default_value="/camera/camera/aligned_depth_to_color/image_raw",
            ),
            DeclareLaunchArgument("color_topic", default_value="/camera/camera/color/image_raw"),
            DeclareLaunchArgument("infra1_topic", default_value="/camera/camera/infra1/image_rect_raw"),
            DeclareLaunchArgument("infra2_topic", default_value="/camera/camera/infra2/image_rect_raw"),
            DeclareLaunchArgument("direct_realsense", default_value="false"),
            DeclareLaunchArgument("listen_address", default_value="0.0.0.0"),
            DeclareLaunchArgument("listen_port", default_value="46020"),
            DeclareLaunchArgument("minimum_depth", default_value="0.20"),
            DeclareLaunchArgument("maximum_depth", default_value="5.00"),
            DeclareLaunchArgument("maximum_fps", default_value="15.0"),
            DeclareLaunchArgument("maximum_width", default_value="1280"),
            DeclareLaunchArgument("capture_width", default_value="1280"),
            DeclareLaunchArgument("capture_height", default_value="720"),
            DeclareLaunchArgument("capture_fps", default_value="6"),
            Node(
                package="duojin_l1w_video_bridge",
                executable="l1w_depth_mjpeg_server",
                name="l1w_depth_mjpeg_server",
                output="screen",
                parameters=[
                    {
                        "depth_topic": LaunchConfiguration("depth_topic"),
                        "color_topic": LaunchConfiguration("color_topic"),
                        "infra1_topic": LaunchConfiguration("infra1_topic"),
                        "infra2_topic": LaunchConfiguration("infra2_topic"),
                        "direct_realsense": LaunchConfiguration("direct_realsense"),
                        "listen_address": LaunchConfiguration("listen_address"),
                        "listen_port": LaunchConfiguration("listen_port"),
                        "minimum_depth": LaunchConfiguration("minimum_depth"),
                        "maximum_depth": LaunchConfiguration("maximum_depth"),
                        "maximum_fps": LaunchConfiguration("maximum_fps"),
                        "maximum_width": LaunchConfiguration("maximum_width"),
                        "capture_width": LaunchConfiguration("capture_width"),
                        "capture_height": LaunchConfiguration("capture_height"),
                        "capture_fps": LaunchConfiguration("capture_fps"),
                    }
                ],
            ),
        ]
    )
