"""Launch the DoubleDecouple-style EKF / least-squares auto-aim node.

    ros2 launch robomini_vision aim.launch.py                 # EKF
    ros2 launch robomini_vision aim.launch.py mode:=0         # least squares
    ros2 launch robomini_vision aim.launch.py side:=red
    ros2 launch robomini_vision aim.launch.py fire:=false
    ros2 launch robomini_vision aim.launch.py ekf_init_seconds:=1.0
"""

import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue


def generate_launch_description():
    params = os.path.join(get_package_share_directory("robomini_vision"),
                          "config", "params.yaml")

    side = LaunchConfiguration("side")
    mode = LaunchConfiguration("mode")
    fire = LaunchConfiguration("fire")
    lead = LaunchConfiguration("lead_time")
    lead_ekf = LaunchConfiguration("ekf_lead_time")
    settle = LaunchConfiguration("ekf_settle_seconds")
    ekf_r = LaunchConfiguration("ekf_r")
    debug_ekf = LaunchConfiguration("debug_ekf")
    debug_compare = LaunchConfiguration("debug_compare")
    init_s = LaunchConfiguration("ekf_init_seconds")
    window = LaunchConfiguration("window")
    min_length = LaunchConfiguration("min_length")
    debug = LaunchConfiguration("debug_image")
    acquisition = LaunchConfiguration("acquisition")

    return LaunchDescription([
        DeclareLaunchArgument("side", default_value="blue", description="blue or red"),
        DeclareLaunchArgument("mode", default_value="0",
                              description="0 = least squares, 1 = EKF"),
        DeclareLaunchArgument("fire", default_value="true", description="auto fire"),
        DeclareLaunchArgument("lead_time", default_value="0.06",
                              description="least-squares lead (s)"),
        DeclareLaunchArgument("ekf_lead_time", default_value="0.20",
                              description="EKF lead (s, roughly flight time)"),
        DeclareLaunchArgument("ekf_settle_seconds", default_value="1.5",
                              description="wait after EKF init before firing (s)"),
        DeclareLaunchArgument("ekf_r", default_value="0.01",
                              description="EKF angle measurement variance"),
        DeclareLaunchArgument("ekf_init_seconds", default_value="1.0",
                              description="EKF initialisation time after first target (s)"),
        DeclareLaunchArgument("window", default_value="60",
                              description="sample window length"),
        DeclareLaunchArgument("min_length", default_value="20",
                              description="minimum samples for least squares"),
        DeclareLaunchArgument("debug_image", default_value="true",
                              description="publish /vision/debug_image"),
        DeclareLaunchArgument("acquisition", default_value="true",
                              description="look at the hub centre while initialising"),
        DeclareLaunchArgument("debug_ekf", default_value="false",
                              description="log EKF initialisation samples"),
        DeclareLaunchArgument("debug_compare", default_value="false",
                              description="compare prediction with /rune/state (diagnostic)"),
        Node(
            package="robomini_vision",
            executable="aim_node",
            name="robomini_vision",
            output="screen",
            parameters=[
                params,
                {
                    "side": side,
                    "mode": ParameterValue(mode, value_type=int),
                    "fire": ParameterValue(fire, value_type=bool),
                    "lead_time": ParameterValue(lead, value_type=float),
                    "ekf_lead_time": ParameterValue(lead_ekf, value_type=float),
                    "ekf_settle_seconds": ParameterValue(settle, value_type=float),
                    "ekf_r": ParameterValue(ekf_r, value_type=float),
                    "ekf_init_seconds": ParameterValue(init_s, value_type=float),
                    "window": ParameterValue(window, value_type=int),
                    "min_length": ParameterValue(min_length, value_type=int),
                    "debug_image": ParameterValue(debug, value_type=bool),
                    "acquisition": ParameterValue(acquisition, value_type=bool),
                    "debug_ekf": ParameterValue(debug_ekf, value_type=bool),
                    "debug_compare": ParameterValue(debug_compare, value_type=bool),
                },
            ],
        ),
    ])
