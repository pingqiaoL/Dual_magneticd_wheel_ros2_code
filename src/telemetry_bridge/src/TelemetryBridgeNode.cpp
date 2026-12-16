#include "telemetry_bridge/TelemetryBridgeNode.hpp"

#include <rcl_interfaces/msg/parameter_descriptor.hpp>

#include <chrono>
#include <cmath>
#include <limits>
#include <stdexcept>

namespace telemetry_bridge
{

TelemetryBridgeNode::TelemetryBridgeNode() : Node("telemetry_bridge_node")
{
    rcl_interfaces::msg::ParameterDescriptor descriptor;
    descriptor.read_only = true; //不允许启动后参数修改
    descriptor.description = "启动配置，修改后重启节点";
    TelemetryConfig config;
    config.device_path = declare_parameter<std::string>("device_path", config.device_path,
                                                        descriptor); //声明为ros2 parameter
    const auto baud_rate =
        declare_parameter<std::int64_t>("baud_rate", config.baud_rate, descriptor);
    if (baud_rate < 0 ||
        static_cast<std::uint64_t>(baud_rate) > std::numeric_limits<unsigned int>::max())
    {
        throw std::invalid_argument("telemetry baud_rate is outside unsigned int range");
    }
    config.baud_rate = static_cast<unsigned int>(baud_rate);
    _driver = std::make_unique<TelemetryDriver>(config);
    _driver->start(); //开启数传驱动
    _thickness_subscription = create_subscription<robot_interfaces::msg::ThicknessReading>(
        "/measurement/thickness", rclcpp::QoS(64).reliable().durability_volatile(),
        [this](const robot_interfaces::msg::ThicknessReading &thick_data)
        { send_thickness(thick_data); });
    _vehicle_subscription = create_subscription<Vehicle>("/vehicle/status", 1,
                                                         [this](const Vehicle &value)
                                                         {
                                                             _vehicle = value;
                                                             _vehicle_received =
                                                                 std::chrono::steady_clock::now();
                                                         });
    _gate_subscription =
        create_subscription<Gate>("/measurement/ready", 1,
                                  [this](const Gate &gate)
                                  {
                                      const bool changed =
                                          _gate.ready != gate.ready || _gate.epoch != gate.epoch;
                                      _gate = gate;
                                      if (changed)
                                      {
                                          report_gate();
                                      }
                                  });
    _vehicle_timer = create_wall_timer(std::chrono::milliseconds(100),
                                       [this]
                                       {
                                           report_vehicle();
                                           report_gate();
                                       });
    _status_publisher =
        create_publisher<diagnostic_msgs::msg::DiagnosticArray>("/telemetry/status", 1);
    _status_timer = create_wall_timer(std::chrono::seconds(1), [this] { report_status(); });
    RCLCPP_INFO(get_logger(), "MK32 数传节点: %s %u 8N1, MAVLink 2, 地址 1/191",
                config.device_path.c_str(), config.baud_rate);
}

TelemetryBridgeNode::~TelemetryBridgeNode()
{
    _driver->stop();
}

void TelemetryBridgeNode::send_thickness(const robot_interfaces::msg::ThicknessReading &thick_data)
{
    const auto age_ms = (now() - rclcpp::Time(thick_data.received_at)).nanoseconds() / 1000000;
    if (!thick_data.finite || !std::isfinite(thick_data.value) || age_ms < 0 ||
        age_ms > MAX_THICKNESS_AGE_MS)
    {
        return;
    }
    (void)_driver->send_named_float("THICKNESS", thick_data.value);
}

void TelemetryBridgeNode::report_vehicle()
{
    const auto age = now() - rclcpp::Time(_vehicle.stamp);
    const bool is_fresh =
        std::chrono::steady_clock::now() - _vehicle_received < std::chrono::milliseconds(500) &&
        age.nanoseconds() >= 0 && age.nanoseconds() < 500000000;
    const bool is_connected = is_fresh && _vehicle.cboard_connected;
    const bool is_known = is_connected && _vehicle.arm_state_known;
    const int position = is_known ? (_vehicle.armed ? 2 : 1) : 0;
    // 只传底盘故障。相机和测厚仪异常不改变锁态。
    auto fault = is_connected ? _vehicle.chassis_fault_flags : Vehicle::BOARD_LOST;
    if (!is_known && is_connected)
    {
        fault |= Vehicle::ARM_INVALID;
    }
    // 两个过渡阶段仅用于显示，保留原有三态锁协议。
    constexpr int WAIT_FOR_OFF = 1 << 16;
    constexpr int CHECKING_MOTORS = 1 << 17;
    if (!fault && _vehicle.waiting_for_off)
    {
        fault = WAIT_FOR_OFF;
    }
    else if (!fault && _vehicle.armed && !_vehicle.motors_ready)
    {
        fault = CHECKING_MOTORS;
    }
    (void)_driver->send_named_int("STM_LINK", is_connected ? 1 : 0);
    (void)_driver->send_named_int("FAULT", static_cast<int32_t>(fault));
    // Keep both status words below 2^24 for decoders that pass named values through float.
    // SYS_STATE: stage, RC, camera, gauge, configuration, feedback, motors, sensor faults.
    const int32_t system =
        is_fresh
            ? (_vehicle.state & 15) | (_vehicle.rc_connected << 4) |
                  (_vehicle.camera_connected << 5) | (_vehicle.thickness_connected << 6) |
                  (_vehicle.motor_config_valid << 7) | (_vehicle.motor_feedback_fresh << 8) |
                  (_vehicle.motors_ready << 9) |
                  (_vehicle.system_fault_flags & (Vehicle::CAMERA_LOST | Vehicle::THICKNESS_LOST))
            : -1;
    // Counts use three bits each. Four-bit masks preserve M0/M1/S0/S1 even for sparse profiles.
    const int32_t motors = is_connected && _vehicle.motor_feedback_fresh
                               ? (_vehicle.motor_count & 7) |
                                     ((_vehicle.motor_online_count & 7) << 3) |
                                     ((_vehicle.motor_enabled_count & 7) << 6) |
                                     ((_vehicle.motor_offline_mask & 15) << 9) |
                                     ((_vehicle.motor_disabled_mask & 15) << 13) |
                                     ((_vehicle.motor_fault_mask & 15) << 17)
                               : -1;
    (void)_driver->send_named_int("SYS_STATE", system);
    (void)_driver->send_named_int("MOT_STATE", motors);
    (void)_driver->send_named_int("VEH_STATE", position);
}

void TelemetryBridgeNode::report_gate()
{
    const auto now_ns = std::chrono::duration_cast<std::chrono::nanoseconds>(
                            std::chrono::steady_clock::now().time_since_epoch())
                            .count();
    const bool is_ready = _gate.ready && _gate.epoch != 0 &&
                          static_cast<uint64_t>(now_ns) < _gate.expires_at_monotonic_ns;
    (void)_driver->send_named_int("MEAS_READY", is_ready ? 1 : 0);
}

// 周期打印数传模块状态。
void TelemetryBridgeNode::report_status()
{
    const auto status = _driver->status();
    if (status.port_open != _last_status.port_open || status.io_errors != _last_status.io_errors ||
        status.written_telemetry != _last_status.written_telemetry ||
        status.discarded_telemetry != _last_status.discarded_telemetry)
    {
        RCLCPP_INFO(get_logger(),
                    "数传: port_open=%s written=%llu discarded=%llu queued=%zu errors=%llu %s",
                    status.port_open ? "true" : "false",
                    static_cast<unsigned long long>(status.written_telemetry),
                    static_cast<unsigned long long>(status.discarded_telemetry),
                    status.queued_frames, static_cast<unsigned long long>(status.io_errors),
                    status.last_error.c_str());
    }
    _last_status = status;

    diagnostic_msgs::msg::DiagnosticArray message;
    message.header.stamp = now();
    diagnostic_msgs::msg::DiagnosticStatus entry;
    entry.name = "telemetry_bridge";
    entry.hardware_id = "mk32";
    entry.level = status.port_open ? entry.OK : entry.WARN;
    entry.message = status.port_open ? "PORT_OPEN" : "PORT_CLOSED";
    const char *peer_state = "UNOBSERVED";
    if (status.last_peer_frame)
    {
        const auto age = robot_common::clock::SteadyClock::now() - *status.last_peer_frame;
        peer_state = age < std::chrono::seconds(3) ? "RECENT_FRAME" : "STALE";
    }
    const auto add_value = [&entry](const std::string &key, const std::string &value)
    {
        diagnostic_msgs::msg::KeyValue item;
        item.key = key;
        item.value = value;
        entry.values.push_back(item);
    };
    add_value("port_open", status.port_open ? "true" : "false");
    add_value("peer_state", peer_state);
    add_value("written_telemetry", std::to_string(status.written_telemetry));
    add_value("discarded_telemetry", std::to_string(status.discarded_telemetry));
    add_value("queued_frames", std::to_string(status.queued_frames));
    add_value("io_errors", std::to_string(status.io_errors));
    add_value("last_error", status.last_error);
    message.status.push_back(entry);
    _status_publisher->publish(message);
}

} // namespace telemetry_bridge

int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try
    {
        rclcpp::spin(std::make_shared<telemetry_bridge::TelemetryBridgeNode>());
    }
    catch (const std::exception &error) //
    {
        RCLCPP_FATAL(rclcpp::get_logger("telemetry_bridge_node"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
