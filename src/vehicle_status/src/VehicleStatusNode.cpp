#include "vehicle_status/VehicleStatusEvaluator.hpp"
#include <rclcpp/rclcpp.hpp>
namespace vehicle_status
{
class VehicleStatusNode final : public rclcpp::Node
{
  public:
    VehicleStatusNode()
        : Node("vehicle_status_node"), evaluator_(settings(), vehicle_status::Clock::now())
    {
        const auto hz = declare_parameter<int>("publish_rate_hz", 10);
        if (hz < 1 || hz > 100)
            throw std::invalid_argument("publish_rate_hz must be 1..100");
        auto board = rclcpp::SensorDataQoS().keep_last(1);
        listen<msg::XrceStatus>("/cboard/xrce_status", board);
        listen<msg::ActuatorArmed>("/cboard/actuator_armed", board);
        listen<msg::InputRc>("/cboard/input_rc", board);
        listen<msg::FailsafeStatus>("/cboard/failsafe_status", board);
        listen<msg::MotorFeedback>("/cboard/motor_feedback", board);
        listen<Camera>("/camera/status", rclcpp::QoS(1));
        listen<msg::ThicknessStatus>("/thickness/status", rclcpp::QoS(1));
        publisher_ = create_publisher<Status>("/vehicle/status", 1);
        timer_ = create_wall_timer(std::chrono::nanoseconds(1000000000 / hz),
                                   [this]()
                                   {
                                       auto result =
                                           evaluator_.evaluate(vehicle_status::Clock::now());
                                       result.stamp = now();
                                       publisher_->publish(result);
                                   });
    }

  private:
    Settings settings()
    {
        Settings s;
        auto read = [this](const char *name, Ms &limit)
        {
            const auto value = declare_parameter<int>(name, limit.count());
            if (value <= 0)
                throw std::invalid_argument(name);
            limit = Ms(value);
        };
        read("startup_timeout_ms", s.startup);
        read("cboard_timeout_ms", s.board);
        read("rc_timeout_ms", s.rc);
        read("armed_timeout_ms", s.arm);
        read("failsafe_timeout_ms", s.failsafe);
        read("motor_feedback_timeout_ms", s.motor);
        read("camera_timeout_ms", s.camera);
        read("thickness_timeout_ms", s.thickness);
        read("motor_enable_timeout_ms", s.enable);
        read("motor_disable_timeout_ms", s.disable);
        read("recovery_stable_ms", s.recovery);
        return s;
    }
    template <class T> void listen(const char *topic, const rclcpp::QoS &qos)
    {
        inputs_.push_back(
            create_subscription<T>(topic, qos, [this](const T &value)
                                   { evaluator_.accept(value, vehicle_status::Clock::now()); }));
    }
    VehicleStatusEvaluator evaluator_;
    std::vector<rclcpp::SubscriptionBase::SharedPtr> inputs_;
    rclcpp::Publisher<Status>::SharedPtr publisher_;
    rclcpp::TimerBase::SharedPtr timer_;
};
} // namespace vehicle_status
int main(int argc, char **argv)
{
    rclcpp::init(argc, argv);
    rclcpp::spin(std::make_shared<vehicle_status::VehicleStatusNode>());
    rclcpp::shutdown();
    return 0;
}
