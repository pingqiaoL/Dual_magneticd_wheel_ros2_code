"""Run inside an isolated ROS domain with networking disabled."""
import os
import subprocess
import time
from pathlib import Path

import rclpy
from ament_index_python.packages import get_package_prefix
from diagnostic_msgs.msg import DiagnosticArray, DiagnosticStatus, KeyValue
from robot_interfaces.msg import (ActuatorArmed, FailsafeStatus, InputRc, MotorFeedback,
                                  ThicknessStatus, VehicleStatus, XrceStatus)


def main():
    if os.environ.get("ROS_DOMAIN_ID") != "87" or set(os.listdir("/sys/class/net")) != {"lo"}:
        raise RuntimeError("Run only in an isolated --network none container on ROS domain 87")
    rclpy.init()
    node = rclpy.create_node("vehicle_replay")
    prefix = Path(get_package_prefix("vehicle_status"))
    received = []
    node.create_subscription(VehicleStatus, "/vehicle/status", received.append, 10)
    link = XrceStatus(connected=True)
    rc = InputRc(channel_count=16)
    arm = ActuatorArmed(valid=True)
    motor = MotorFeedback(count=3, configured=[True]*3+[False], protocol=[1, 1, 1, 0])
    diag = DiagnosticStatus(name="camera_capture", message="CAPTURING")
    th = ThicknessStatus(port_open=True, communication_ready=True,
                         connection_state=ThicknessStatus.ONLINE)
    sources = {
        "/cboard/xrce_status": link, "/cboard/input_rc": rc,
        "/cboard/actuator_armed": arm, "/cboard/failsafe_status": FailsafeStatus(),
        "/cboard/motor_feedback": motor, "/thickness/status": th,
        "/camera/status": DiagnosticArray(status=[diag]),
    }
    pubs = [(node.create_publisher(type(v), k, 1), v) for k, v in sources.items()]
    proc = subprocess.Popen([str(prefix / "lib/vehicle_status/vehicle_status_node"),
                             "--ros-args", "--params-file",
                             str(prefix / "share/vehicle_status/config/vehicle_status.yaml")])

    def wait_for(label, expected, check):
        received.clear()
        deadline = time.monotonic()+6
        while time.monotonic() < deadline and proc.poll() is None:
            stamp = time.monotonic_ns()//1000
            rc.timestamp_last_signal = stamp
            motor.timestamp_sample = [stamp]*3+[0]
            diag.values = [KeyValue(key="captured_frames", value=str(stamp))]
            for pub, sample in pubs:
                if hasattr(sample, "timestamp"):
                    sample.timestamp = stamp
                pub.publish(sample)
            rclpy.spin_once(node, timeout_sec=0.04)
            if received:
                s = received[-1]
                if s.state == expected and check(s):
                    print(label, s.state, s.standby_ready, s.vehicle_ready, s.fault_flags)
                    return
            time.sleep(0.02)
        raise RuntimeError((label, received[-1:]))

    try:
        wait_for("locked", 3, lambda s: s.standby_ready and not s.motors_ready)
        arm.armed = True
        arm.armed_since = time.monotonic_ns()//1000
        motor.online = motor.enabled = [True]*3+[False]
        motor.error = [1, 1, 1, 0]
        wait_for("running", 5, lambda s: s.vehicle_ready and s.motor_enabled_count == 3)
        motor.online = [True, True, False, False]
        wait_for("S0 lost", 6, lambda s: s.motor_offline_mask == 4 and not s.vehicle_ready)
        motor.online = [True]*3+[False]
        wait_for("recovered", 5, lambda s: s.vehicle_ready)
        th.port_open = False
        wait_for("sensor", 6, lambda s: s.chassis_healthy and not s.thickness_connected)
        th.port_open = True
        link.connected = False
        wait_for("disconnected", 9, lambda s: not s.arm_state_known and not s.vehicle_ready)
        link.connected = True
        link.session_count += 1
        wait_for("new session", 5, lambda s: s.vehicle_ready and not s.fault_flags)
    finally:
        proc.terminate()
        proc.wait(timeout=5)
        node.destroy_node()
        rclpy.shutdown()


if __name__ == "__main__":
    main()
