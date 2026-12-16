"""Exercise the installed manager and bridge using ROS + PTY in a networkless container."""
import os
import pty
import struct
import subprocess
import time
from pathlib import Path

import rclpy
from ament_index_python.packages import get_package_prefix
from robot_interfaces.msg import ThicknessControlStatus as Control, VehicleStatus as Vehicle
from robot_interfaces.msg import ThicknessReading


def run():
    if os.getenv("ROS_DOMAIN_ID") != "87" or set(os.listdir("/sys/class/net")) != {"lo"}:
        raise RuntimeError("Use --network none and ROS_DOMAIN_ID=87")
    rclpy.init()
    node = rclpy.create_node("bridge_test")
    master, slave = pty.openpty()
    os.set_blocking(master, False)
    children = []
    car = node.create_publisher(Vehicle, "/vehicle/status", 1)
    gate = node.create_publisher(Control, "/cboard/thickness_control_status", 1)
    meter = node.create_publisher(ThicknessReading, "/thickness/reading", 1)
    status = Vehicle(cboard_connected=True, arm_state_known=True)
    pending = bytearray()
    capture = bytearray()
    values = {}
    heartbeats = []

    def launch(pkg, param):
        exe = Path(get_package_prefix(pkg)) / "lib" / pkg / (pkg+"_node")
        children.append(subprocess.Popen([str(exe), "--ros-args", "-p", param]))

    def drain():
        try:
            pending.extend(os.read(master, 65536))
        except BlockingIOError:
            pass
        while len(pending) >= 12:
            assert pending[0] == 253
            size = pending[1]+12
            if len(pending) < size:
                return
            frame = pending[:size]
            del pending[:size]
            capture.extend(frame)
            mid = int.from_bytes(frame[7:10], "little")
            if mid == 0:
                heartbeats.append(time.monotonic())
            if mid in (251, 252):
                key = frame[18:-2].rstrip(bytes(1)).decode()
                values[key] = struct.unpack_from("<i" if mid == 252 else "<f", frame, 14)[0]

    def check(name, expected, ready=False, publish=True, reading=False, duration=.55):
        values.clear()
        deadline = time.monotonic()+duration
        while time.monotonic() < deadline:
            assert all(child.poll() is None for child in children)
            if publish:
                status.stamp = node.get_clock().now().to_msg()
                car.publish(status)
            if ready is not None:
                gate.publish(Control(timestamp=time.monotonic_ns()//1000, measurement_ready=ready,
                                     ready_since=1 if ready else 0))
            if reading:
                meter.publish(ThicknessReading(received_at=node.get_clock().now().to_msg(),
                                               finite=True, value=12.5))
            rclpy.spin_once(node, timeout_sec=.03)
            drain()
        actual = tuple(values[k] for k in ("STM_LINK", "VEH_STATE", "FAULT", "MEAS_READY"))
        print(name, actual, flush=True)
        assert actual == expected, values
        if name in ("absent", "stale"):
            assert values["SYS_STATE"] == values["MOT_STATE"] == -1
        if name == "locked":
            assert values["SYS_STATE"] == 499 and values["MOT_STATE"] == 3587
        if name == "fault":
            assert values["MOT_STATE"] == (3 | 2 << 3 | 2 << 6 | 4 << 9)
        if name == "clear":
            assert values["SYS_STATE"] & Vehicle.CAMERA_LOST
        if reading:
            assert values.get("THICKNESS") == 12.5
        elif name == "ready_without_reading":
            assert "THICKNESS" not in values

    try:
        launch("telemetry_bridge", "device_path:="+os.ttyname(slave))
        launch("measurement_manager", "use_cboard_ready:=true")
        check("absent", (0, 0, 1, 0), publish=False, duration=2)
        status.waiting_for_off = True
        check("interlock", (1, 1, 65536, 0))
        status.waiting_for_off = False
        status.state = 3
        status.motor_count = 3
        status.motor_feedback_fresh = status.motor_config_valid = True
        status.rc_connected = status.camera_connected = status.thickness_connected = True
        status.motor_offline_mask = 7
        check("locked", (1, 1, 0, 0))
        status.armed = True
        status.state = 4
        check("checking", (1, 2, 131072, 0))
        status.motors_ready = True
        status.state = 5
        status.motor_online_count = status.motor_enabled_count = 3
        status.motor_offline_mask = 0
        check("ready_without_reading", (1, 2, 0, 1), True)
        check("reading", (1, 2, 0, 1), True, reading=True)
        status.chassis_fault_flags = Vehicle.MOTOR_NOT_READY
        status.motors_ready = False
        status.state = 6
        status.motor_online_count = status.motor_enabled_count = 2
        status.motor_offline_mask = 4
        check("fault", (1, 2, 256, 0), None, duration=.8)
        status.chassis_fault_flags = 0
        status.motors_ready = True
        status.system_fault_flags = Vehicle.CAMERA_LOST
        status.camera_connected = False
        status.motor_online_count = status.motor_enabled_count = 3
        status.motor_offline_mask = 0
        check("clear", (1, 2, 0, 0))
        check("stale", (0, 0, 1, 0), publish=False, duration=.9)
        status.arm_state_known = False
        check("unknown", (1, 0, 4, 0))
        status.arm_state_known = True
        status.camera_connected = True
        status.system_fault_flags = 0
        status.state = 5
        check("recovered", (1, 2, 0, 0))
        assert len(heartbeats) >= 4
        if os.getenv("CAPTURE"):
            Path(os.environ["CAPTURE"]).write_bytes(capture)
    finally:
        for child in children:
            child.terminate()
            child.wait(timeout=5)
        node.destroy_node()
        rclpy.shutdown()
        os.close(master)
        os.close(slave)


if __name__ == "__main__":
    run()
