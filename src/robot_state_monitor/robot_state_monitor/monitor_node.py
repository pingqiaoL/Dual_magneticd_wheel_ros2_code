import math
import sys
import time
from functools import partial
from pathlib import Path

import rclpy
import yaml
from ament_index_python.packages import get_package_share_directory
from rclpy.clock import Clock, ClockType
from rclpy.executors import ExternalShutdownException
from rclpy.node import Node
from rclpy.qos import DurabilityPolicy, QoSProfile, ReliabilityPolicy
from rosidl_runtime_py.utilities import get_message


def load_config(path):
    with Path(path).open(encoding="utf-8") as stream:
        config = yaml.safe_load(stream)
    if not isinstance(config, dict):
        raise ValueError("配置必须是 YAML 映射")
    period = config.get("print_period_ms", 1000)
    sources = config.get("sources")
    if type(period) is not int or period <= 0 or not isinstance(sources, list) or not sources:
        raise ValueError("需要正整数 print_period_ms 和非空 sources 列表")

    names = set()
    for index, source in enumerate(sources):
        if not isinstance(source, dict):
            raise ValueError(f"sources[{index}] 必须是映射")
        for key in ("name", "topic", "type"):
            if not isinstance(source.get(key), str) or not source[key].strip():
                raise ValueError(f"sources[{index}].{key} 必须是非空字符串")
        name = source["name"]
        if name in names:
            raise ValueError(f"来源名称重复：{name}")
        names.add(name)
        fields = source.get("fields")
        if not isinstance(fields, list) or not fields or any(
            not isinstance(field, str) or not all(field.split(".")) for field in fields
        ):
            raise ValueError(f"{name} 的 fields 必须包含非空字段名")
        if source.get("qos", "reliable") not in ("reliable", "best_effort"):
            raise ValueError(f"{name} 的 qos 必须是 reliable 或 best_effort")
        if "stale_ms" in source and (
            type(source["stale_ms"]) is not int or source["stale_ms"] <= 0
        ):
            raise ValueError(f"{name} 的 stale_ms 必须是正整数")
        zero_fields = source.get("zero_fields", [])
        if not isinstance(zero_fields, list) or any(field not in fields for field in zero_fields):
            raise ValueError(f"{name} 的 zero_fields 必须是 fields 中的字段列表")
        if "diagnostic_name" in source and (
            source["type"] != "diagnostic_msgs/msg/DiagnosticArray"
            or not isinstance(source["diagnostic_name"], str)
            or not source["diagnostic_name"]
        ):
            raise ValueError(f"{name} 的 diagnostic_name 需要有效的 DiagnosticArray 条目名")
    return period, sources


def get_field(sample, path):
    for segment in path.split("."):
        if isinstance(sample, dict):
            sample = sample.get(segment)
        elif segment.isdecimal() and hasattr(sample, "__getitem__"):
            index = int(segment)
            sample = sample[index] if index < len(sample) else None
        else:
            sample = getattr(sample, segment, None)
    return sample


class RobotStateMonitor(Node):
    def __init__(self):
        super().__init__("robot_state_monitor")
        self._latest = {}

    def start(self):
        default_path = Path(get_package_share_directory("robot_state_monitor")) / "config/monitor.yaml"
        config_file = self.declare_parameter("config_file", str(default_path)).value
        period_ms, self._sources = load_config(config_file)
        for source in self._sources:
            self.subscribe_source(source)
        self._timer = self.create_timer(
            period_ms / 1000, self.print_snapshot, clock=Clock(clock_type=ClockType.STEADY_TIME)
        )

    def subscribe_source(self, source):
        try:
            message_type = get_message(source["type"])
        except (ImportError, AttributeError, ValueError) as error:
            raise ValueError(f"{source['topic']} 无法加载 {source['type']}: {error}") from error
        reliability = (
            ReliabilityPolicy.BEST_EFFORT
            if source.get("qos") == "best_effort"
            else ReliabilityPolicy.RELIABLE
        )
        qos = QoSProfile(depth=1, reliability=reliability, durability=DurabilityPolicy.VOLATILE)
        self.create_subscription(message_type, source["topic"], partial(self.on_sample, source), qos)

    def on_sample(self, source, message):
        if "diagnostic_name" in source:
            entry = next(
                (entry for entry in message.status if entry.name == source["diagnostic_name"]), None
            )
            if entry is None:
                return
            message = {
                "level": entry.level,
                "message": entry.message,
                "values": {value.key: value.value for value in entry.values},
            }
        fields = {field: get_field(message, field) for field in source["fields"]}
        self._latest[source["name"]] = (time.monotonic_ns(), fields)

    def print_snapshot(self):
        lines = []
        now_ns = time.monotonic_ns()
        for source in self._sources:
            name = source["name"]
            snapshot = self._latest.get(name)
            zero_fields = source.get("zero_fields", [])
            if snapshot is None:
                zeros = "  ".join(f"{field}=0" for field in zero_fields)
                lines.append(f"  {name} [未收到]  {zeros}".rstrip())
                continue
            received_ns, fields = snapshot
            age_ms = (now_ns - received_ns) // 1_000_000
            stale_ms = source.get("stale_ms")
            is_stale = stale_ms is not None and age_ms >= stale_ms
            status = "超时" if is_stale else "最近值"
            values = []
            for key, value in fields.items():
                if key in zero_fields:
                    is_invalid = value is None or (isinstance(value, float) and not math.isfinite(value))
                    if is_invalid and not is_stale:
                        status = "无效"
                    if is_stale or is_invalid:
                        value = 0
                values.append(f"{key}={value if value is not None else '字段不可用'}")
            lines.append(f"  {name} [{status} {age_ms} ms]  " + "  ".join(values))
        self.get_logger().info("整机状态\n" + "\n".join(lines))


def main(args=None):
    rclpy.init(args=args)
    node = None
    try:
        node = RobotStateMonitor()
        node.start()
        rclpy.spin(node)
        return 0
    except (KeyboardInterrupt, ExternalShutdownException):
        return 0
    except (ValueError, OSError, yaml.YAMLError) as error:
        print(f"robot_state_monitor: {error}", file=sys.stderr)
        return 1
    finally:
        if node is not None:
            node.destroy_node()
        rclpy.try_shutdown()
