from setuptools import setup

package_name = "robot_state_monitor"

setup(
    name=package_name,
    version="0.1.0",
    packages=[package_name],
    data_files=[
        ("share/ament_index/resource_index/packages", ["resource/" + package_name]),
        ("share/" + package_name, ["package.xml"]),
        ("share/" + package_name + "/config", ["config/monitor.yaml"]),
    ],
    maintainer="robot",
    maintainer_email="a46581807@gmail.com",
    description="YAML-configured ROS robot state monitor",
    license="TODO: License declaration",
    entry_points={
        "console_scripts": [
            "robot_state_monitor = robot_state_monitor.monitor_node:main",
        ],
    },
)
