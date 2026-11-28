"""Solo hub_node (UART verso la scheda) con config/hub.yaml."""
import os

from ament_index_python.packages import get_package_share_directory
from launch import LaunchDescription
from launch_ros.actions import Node


def generate_launch_description():
    hub = os.path.join(get_package_share_directory('pasqualo_hub'), 'config', 'hub.yaml')
    return LaunchDescription([
        Node(package='pasqualo_hub', executable='hub_node', name='hub_node',
             parameters=[hub], output='screen'),
    ])
