"""在隔离 ROS 域测试四槽电机和 XRCE 打印，不依赖串口设备。"""
import time
import unittest
from unittest.mock import Mock, patch

import rclpy
from rclpy.qos import qos_profile_sensor_data
from robot_interfaces.msg import MotorFeedback, XrceStatus, VehicleStatus
from robot_state_monitor.monitor_node import RobotStateMonitor


class MonitorTest(unittest.TestCase):
    def test_feedback_and_session(self):
        # 仅向本进程专用测试话题发布，避免碰到实车订阅者。
        rclpy.init(args=["--ros-args",
                         "-r", "/cboard/motor_feedback:=/monitor_test/motor_feedback",
                         "-r", "/cboard/xrce_status:=/monitor_test/xrce_status"])
        self.addCleanup(rclpy.try_shutdown)
        node = RobotStateMonitor()
        try:
            node.start()
            node._timer.cancel()
            logger = Mock()

            def snapshot():
                with patch.object(node, "get_logger", return_value=logger):
                    node.print_snapshot()
                return logger.info.call_args.args[0]

            def deliver(topic, msg, name):
                pub = node.create_publisher(type(msg), topic, qos_profile_sensor_data)
                deadline = time.monotonic() + 4
                while name not in node._latest and time.monotonic() < deadline:
                    pub.publish(msg)
                    rclpy.spin_once(node, timeout_sec=0.05)
                self.assertIn(name, node._latest)
                node.destroy_publisher(pub)

            self.assertIn("CAN 电机反馈 [未收到]", snapshot())
            sample = MotorFeedback(count=3)
            sample.configured = [True, True, False, True]
            sample.enabled = [True, False, False, False]
            sample.protocol = [1, 1, 0, 1]
            sample.online = [True, False, False, False]
            sample.timestamp_sample = [100, 100, 0, 0]
            sample.torque = [1.25, 4.25, 6.5, 9.5]
            deliver("/cboard/motor_feedback", sample, "CAN 电机反馈")
            link = XrceStatus(connected=True, session_count=2, missed_pings=1)
            deliver("/cboard/xrce_status", link, "C板 XRCE 会话")

            def age(name, ms):
                node._latest[name] = (time.monotonic_ns() - ms * 1000000, node._latest[name][1])

            vehicle = next(s for s in node._sources if s["topic"] == "/vehicle/status")
            node.on_sample(vehicle, VehicleStatus(state=3, arm_state_known=True))
            self.assertIn("待机就绪  已锁定", snapshot())
            age("整车状态", 500)
            self.assertNotIn("待机就绪", snapshot())
            self.assertIn("整车状态 [超时", snapshot())
            age("CAN 电机反馈", 0)
            text = snapshot()
            self.assertIn("会话次数=2  连续心跳失败=1", text)
            self.assertIn("转矩=1.250", text)
            self.assertNotIn("4.250", text)
            self.assertIn("已配置 3/4  在线 1/3  已使能 1/3", text)
            self.assertRegex(text, "M0 .*在线  已使能")
            self.assertRegex(text, "M1 .*离线")
            self.assertNotIn("S0  ID=", text)
            self.assertRegex(text, "S1 .*暂无样本")
            source = next(s for s in node._sources if s.get("format") == "motor_feedback")
            sample.timestamp_sample = [100, 100, 0, 101]
            sample.online = [True, False, False, True]
            sample.error = [1, 0, 0, 10]
            node.on_sample(source, sample)
            text = snapshot()
            self.assertIn("在线 2/3  已使能 1/3", text)
            self.assertRegex(text, "S1 .*未确认使能.*状态码=10")
            sample.count = 4
            node.on_sample(source, sample)
            self.assertIn("与 configured 不一致", snapshot())
            sample.count = 3
            node.on_sample(source, sample)
            age("CAN 电机反馈", 500)
            age("C板 XRCE 会话", 800)
            text = snapshot()
            self.assertIn("CAN 电机反馈 [超时", text)
            self.assertIn("C板 XRCE 会话 [超时", text)
            self.assertNotIn("转矩=", text)
            self.assertNotIn("已连接", text)
            node.on_sample(next(s for s in node._sources if s["topic"] == "/cboard/xrce_status"),
                           XrceStatus(connected=True, session_count=3))
            self.assertIn("会话次数=3", snapshot())
        finally:
            node.destroy_node()


if __name__ == "__main__":
    unittest.main()
