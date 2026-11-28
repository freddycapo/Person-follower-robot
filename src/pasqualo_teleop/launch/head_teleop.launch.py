"""
PS5 -> head_teleop -> hub_node -> UART -> servo pan/tilt.

Esempi:
ros2 launch pasqualo_teleop head_teleop.launch.py
ros2 launch pasqualo_teleop head_teleop.launch.py log_frames:=true  (stampa i frame inviati)
ros2 launch pasqualo_teleop head_teleop.launch.py port:=/tmp/ttyFAKE  (seriale finta, socat)
"""
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch.actions import DeclareLaunchArgument
from launch.substitutions import LaunchConfiguration
from launch_ros.actions import Node
from launch_ros.parameter_descriptions import ParameterValue


def generate_launch_description():
    ps5 = os.path.join(get_package_share_directory('pasqualo_teleop'), 'config', 'ps5.yaml')
    hub = os.path.join(get_package_share_directory('pasqualo_hub'), 'config', 'hub.yaml')

    port = LaunchConfiguration('port')
    log_frames = LaunchConfiguration('log_frames')

    return LaunchDescription([
        DeclareLaunchArgument('port', default_value='/dev/ttyAMA0'),
        DeclareLaunchArgument('log_frames', default_value='false'),

        Node(package='joy', executable='game_controller_node', name='game_controller_node',
             parameters=[ps5], output='screen'),
        Node(package='pasqualo_teleop', executable='head_teleop', name='head_teleop',
             parameters=[ps5], output='screen'),
        Node(package='pasqualo_hub', executable='hub_node', name='hub_node',
             parameters=[hub, {
                 'port': port,
                 'log_frames': ParameterValue(log_frames, value_type=bool),
             }],
             output='screen'),
    ])
