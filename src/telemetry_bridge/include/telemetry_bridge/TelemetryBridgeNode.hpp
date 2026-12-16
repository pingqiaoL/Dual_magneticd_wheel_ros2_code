#pragma once

#include "telemetry_bridge/TelemetryDriver.hpp"

#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <rclcpp/rclcpp.hpp>
#include <robot_interfaces/msg/thickness_reading.hpp>

#include <robot_interfaces/msg/measurement_ready.hpp>
#include <robot_interfaces/msg/vehicle_status.hpp>
#include <memory>

namespace telemetry_bridge
{

class TelemetryBridgeNode final : public rclcpp::Node
{
  public:
    TelemetryBridgeNode();
    ~TelemetryBridgeNode() override;

  private:
    static constexpr std::int64_t MAX_THICKNESS_AGE_MS = 1000;

    void send_thickness(const robot_interfaces::msg::ThicknessReading &thick_data);
    using Vehicle = robot_interfaces::msg::VehicleStatus;
    using Gate = robot_interfaces::msg::MeasurementReady;
    void report_vehicle();
    void report_gate();
    Vehicle _vehicle;
    Gate _gate;
    std::chrono::steady_clock::time_point _vehicle_received{};
    rclcpp::Subscription<Vehicle>::SharedPtr _vehicle_subscription;
    rclcpp::Subscription<Gate>::SharedPtr _gate_subscription;
    void report_status();

    std::unique_ptr<TelemetryDriver> _driver;
    TelemetryStatus _last_status;
    rclcpp::Publisher<diagnostic_msgs::msg::DiagnosticArray>::SharedPtr _status_publisher;
    rclcpp::Subscription<robot_interfaces::msg::ThicknessReading>::SharedPtr
        _thickness_subscription;
    rclcpp::TimerBase::SharedPtr _vehicle_timer;
    rclcpp::TimerBase::SharedPtr _status_timer;
};

} // namespace telemetry_bridge
