#include "measurement_manager/MeasurementManagerNode.hpp"

#include <cinttypes>
#include <cmath>
#include <exception>
#include <stdexcept>

using namespace std::chrono_literals;

MeasurementManagerNode::MeasurementManagerNode() : Node("measurement_manager_node")
{
    _processed_data_publisher = create_publisher<robot_interfaces::msg::ThicknessReading>(
        "/measurement/thickness", rclcpp::QoS(64).reliable().durability_volatile());
    _gate_publisher =
        create_publisher<robot_interfaces::msg::MeasurementReady>("/measurement/ready", 1);
    _gate_timer = create_wall_timer(100ms,
                                    [this]
                                    {
                                        expire_ready();
                                        publish_ready();
                                    });
    _use_cboard_ready = declare_parameter<bool>("use_cboard_ready", false);
    if (_use_cboard_ready)
    {
        const auto ready_timeout_ms = declare_parameter<int64_t>("cboard_ready_timeout_ms", 300);
        if (ready_timeout_ms <= 0 || ready_timeout_ms > 60000)
        {
            throw std::invalid_argument("cboard_ready_timeout_ms must be in [1, 60000]");
        }
        _ready_timeout = std::chrono::milliseconds(ready_timeout_ms);
        _ready_subscription = create_subscription<robot_interfaces::msg::ThicknessControlStatus>(
            "/cboard/thickness_control_status", rclcpp::QoS(1).best_effort().durability_volatile(),
            [this](const robot_interfaces::msg::ThicknessControlStatus &message)
            { on_cboard_status(message); });
        _ready_timer = create_wall_timer(25ms, [this] { expire_ready(); });
    }
    else
    {
        on_measurement_ready(true);
    }
    _thick_data_subscription = create_subscription<robot_interfaces::msg::ThicknessReading>(
        "/thickness/reading", rclcpp::QoS(64).reliable().durability_volatile(),
        [this](const robot_interfaces::msg::ThicknessReading &thick_data)
        { update_data(thick_data); });
    RCLCPP_INFO(get_logger(), "测厚管理模式: %s", _use_cboard_ready ? "等待 C 板就绪" : "独立测厚");
}
// 测量状态判断。
void MeasurementManagerNode::on_measurement_ready(bool is_ready)
{
    if (is_ready && !_is_measurement_enabled)
    {
        // 重复的就绪状态不刷新时间，避免持续状态上报阻止正常测量发布。
        _enabled_at = now();
    }
    if (_is_measurement_enabled != is_ready)
    {
        _is_measurement_enabled = is_ready;
        publish_ready();
    }
}
// 发布实际放行结果。有效期不超过 C 板截止时间，管理节点停止时也能自动过期。
void MeasurementManagerNode::publish_ready()
{
    robot_interfaces::msg::MeasurementReady gate;
    if (_is_measurement_enabled)
    {
        auto deadline = std::chrono::steady_clock::now() + 300ms;
        if (_use_cboard_ready && _ready_deadline < deadline)
        {
            deadline = _ready_deadline;
        }
        gate.ready = true;
        gate.epoch =
            _use_cboard_ready ? _ready_since : static_cast<uint64_t>(_enabled_at.nanoseconds());
        gate.expires_at_monotonic_ns =
            std::chrono::duration_cast<std::chrono::nanoseconds>(deadline.time_since_epoch())
                .count();
    }
    _gate_publisher->publish(gate);
}

void MeasurementManagerNode::on_cboard_status(
    const robot_interfaces::msg::ThicknessControlStatus &message)
{
    expire_ready();
    if (message.timestamp == 0 || message.timestamp == _last_board_timestamp)
    {
        return;
    }
    // MCU 重启时先关闸，等下一个时间递增的状态再恢复。
    if (message.timestamp < _last_board_timestamp)
    {
        _last_board_timestamp = message.timestamp;
        _ready_since = 0;
        on_measurement_ready(false);
        return;
    }

    _last_board_timestamp = message.timestamp;
    _ready_deadline = std::chrono::steady_clock::now() + _ready_timeout;
    const bool is_ready = message.measurement_ready && message.ready_since != 0 &&
                          message.ready_since <= message.timestamp;
    if (!is_ready || message.ready_since != _ready_since)
    {
        on_measurement_ready(false);
    }
    _ready_since = is_ready ? message.ready_since : 0;
    on_measurement_ready(is_ready);
}

void MeasurementManagerNode::expire_ready()
{
    if (_use_cboard_ready && std::chrono::steady_clock::now() >= _ready_deadline)
    {
        _ready_since = 0;
        on_measurement_ready(false);
    }
}

// 处理测厚数据。
void MeasurementManagerNode::update_data(const robot_interfaces::msg::ThicknessReading &thick_data)
{
    expire_ready();
    if (!_is_measurement_enabled || !thick_data.finite || !std::isfinite(thick_data.value) ||
        rclcpp::Time(thick_data.received_at) < _enabled_at)
    {
        return;
    }

    robot_interfaces::msg::ThicknessReading process_data = thick_data;
    _processed_data_publisher->publish(process_data);
    RCLCPP_INFO(get_logger(), "测量: seq=%" PRIu64 " value=%.9g um", thick_data.sequence,
                static_cast<double>(thick_data.value));
}

// 单元测试提供自己的 main；正常构建包含下方节点入口。
#ifndef MEASUREMENT_MANAGER_NO_MAIN
int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    try
    {
        rclcpp::spin(std::make_shared<MeasurementManagerNode>());
    }
    catch (const std::exception &error)
    {
        RCLCPP_FATAL(rclcpp::get_logger("measurement_manager_node"), "%s", error.what());
        rclcpp::shutdown();
        return 1;
    }
    rclcpp::shutdown();
    return 0;
}
#endif
