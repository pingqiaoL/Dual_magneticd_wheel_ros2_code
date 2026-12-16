#pragma once

#include <chrono>
#include <rclcpp/rclcpp.hpp>
#include <robot_interfaces/msg/measurement_ready.hpp>
#include <robot_interfaces/msg/thickness_control_status.hpp>
#include <robot_interfaces/msg/thickness_reading.hpp>

// 业务启停与测厚数据转发；使用单线程 executor，不负责设备协议和数传串口。
class MeasurementManagerNode final : public rclcpp::Node
{
  public:
    MeasurementManagerNode();

    // true 持续发布后续新读数，false 停止发布，不停止仪器采集。
    void on_measurement_ready(bool is_ready);

  private:
    void on_cboard_status(const robot_interfaces::msg::ThicknessControlStatus &message);
    void expire_ready();
    void publish_ready();
    rclcpp::Publisher<robot_interfaces::msg::MeasurementReady>::SharedPtr _gate_publisher;
    rclcpp::TimerBase::SharedPtr _gate_timer;
    void update_data(const robot_interfaces::msg::ThicknessReading &thick_data);

    bool _use_cboard_ready{false};
    bool _is_measurement_enabled{false};
    uint64_t _ready_since{0};
    uint64_t _last_board_timestamp{0};
    std::chrono::milliseconds _ready_timeout{300};
    std::chrono::steady_clock::time_point _ready_deadline{};
    rclcpp::TimerBase::SharedPtr _ready_timer;
    rclcpp::Subscription<robot_interfaces::msg::ThicknessControlStatus>::SharedPtr
        _ready_subscription;
    rclcpp::Time _enabled_at{0, 0, RCL_ROS_TIME};
    rclcpp::Subscription<robot_interfaces::msg::ThicknessReading>::SharedPtr
        _thick_data_subscription;
    rclcpp::Publisher<robot_interfaces::msg::ThicknessReading>::SharedPtr _processed_data_publisher;
};
