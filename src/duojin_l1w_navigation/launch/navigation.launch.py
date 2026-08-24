import os
import tempfile

import yaml
from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import (
    DeclareLaunchArgument,
    EmitEvent,
    GroupAction,
    IncludeLaunchDescription,
    LogInfo,
    OpaqueFunction,
    RegisterEventHandler,
    SetLaunchConfiguration,
)
from launch.event_handlers import OnShutdown
from launch.events import Shutdown
from launch.launch_description_sources import PythonLaunchDescriptionSource
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import SetRemap

from duojin_l1w_navigation.parameter_overlay import l1w_navigation_parameters


def _prepare(context):
    vendor_share = get_package_share_directory("robot_navigo")
    source_path = os.path.join(vendor_share, "params", "navigo_params.yaml")
    try:
        with open(source_path, "r", encoding="utf-8") as source_file:
            parameters = l1w_navigation_parameters(yaml.safe_load(source_file))
        handle = tempfile.NamedTemporaryFile(
            mode="w",
            prefix="duojin_l1w_navigation_",
            suffix=".yaml",
            delete=False,
            encoding="utf-8",
        )
        with handle:
            yaml.safe_dump(parameters, handle, sort_keys=False)
    except Exception as error:
        return [
            LogInfo(msg=f"Cannot prepare L1W navigation parameters: {error}"),
            EmitEvent(event=Shutdown(reason=str(error))),
        ]
    context.launch_configurations["generated_params_file"] = handle.name
    return [LogInfo(msg=f"L1W navigation parameters: {handle.name}")]


def _cleanup(context):
    path = context.launch_configurations.get("generated_params_file", "")
    if path:
        try:
            os.unlink(path)
        except FileNotFoundError:
            pass
    return []


def generate_launch_description():
    vendor_launch = os.path.join(
        get_package_share_directory("robot_navigo"), "launch", "bringup_launch.py"
    )
    return LaunchDescription(
        [
            DeclareLaunchArgument("map", description="Approved bundle map.yaml path"),
            OpaqueFunction(function=_prepare),
            SetLaunchConfiguration("use_sim_time", "false"),
            GroupAction(
                [
                    SetRemap(src="/cmd_vel", dst="/cmd_vel/nav"),
                    SetRemap(src="cmd_vel", dst="/cmd_vel/nav"),
                    IncludeLaunchDescription(
                        PythonLaunchDescriptionSource(vendor_launch),
                        launch_arguments={
                            "map": LaunchConfiguration("map"),
                            "params_file": LaunchConfiguration(
                                "generated_params_file"
                            ),
                            "use_sim_time": "false",
                            "autostart": "true",
                            "use_composition": "true",
                        }.items(),
                    ),
                ]
            ),
            RegisterEventHandler(OnShutdown(on_shutdown=[OpaqueFunction(function=_cleanup)])),
        ]
    )
