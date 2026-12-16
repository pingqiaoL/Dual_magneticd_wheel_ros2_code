#pragma once
#include <diagnostic_msgs/msg/diagnostic_array.hpp>
#include <robot_interfaces/msg/actuator_armed.hpp>
#include <robot_interfaces/msg/failsafe_status.hpp>
#include <robot_interfaces/msg/input_rc.hpp>
#include <robot_interfaces/msg/motor_feedback.hpp>
#include <robot_interfaces/msg/thickness_status.hpp>
#include <robot_interfaces/msg/vehicle_status.hpp>
#include <robot_interfaces/msg/xrce_status.hpp>
#include <chrono>
#include <optional>

namespace vehicle_status
{
namespace msg = robot_interfaces::msg;
using Status = msg::VehicleStatus;
using Camera = diagnostic_msgs::msg::DiagnosticArray;
using Clock = std::chrono::steady_clock;
using Time = Clock::time_point;
using Ms = std::chrono::milliseconds;
struct Settings
{
    Ms startup{5000}, board{800}, rc{500}, arm{500}, failsafe{500}, motor{500}, camera{3000},
        thickness{3000}, enable{1000}, disable{1000}, recovery{300};
};

template <class T> struct Sample
{
    T value{};
    std::optional<Time> received;
    bool fresh(Time now, Ms limit) const
    {
        return received && now >= *received && now - *received < limit;
    }
};

class MotorStatusEvaluator
{
  public:
    void observe(const msg::MotorFeedback &m);
    void evaluate(Status &s, const msg::MotorFeedback &m, uint64_t since, uint64_t arm_stamp,
                  uint64_t epoch, Time now, const Settings &cfg);
    void reset_confirmation();

  private:
    uint32_t _faults{};
    std::array<uint64_t, 4> _fault_sample{};
    std::optional<Time> _transition;
    uint64_t _since{}, _lock_stamp{};
    bool _confirmed{};
    uint32_t _unexpected{};
};

class VehicleStatusEvaluator
{
  public:
    explicit VehicleStatusEvaluator(Settings cfg, Time start) : _cfg(cfg), _start(start)
    {
    }
    void accept(const msg::XrceStatus &, Time);
    void accept(const msg::ActuatorArmed &, Time);
    void accept(const msg::InputRc &v, Time t)
    {
        store(_rc, v, t);
    }
    void accept(const msg::FailsafeStatus &v, Time t)
    {
        store(_fs, v, t);
    }
    void accept(const msg::MotorFeedback &, Time);
    void accept(const Camera &, Time);
    void accept(const msg::ThicknessStatus &v, Time t)
    {
        _thickness = {v, t};
    }
    Status evaluate(Time now);

  private:
    void reset_board();
    template <class T> bool store(Sample<T> &slot, const T &v, Time t)
    {
        if (!v.timestamp || !_link.value.connected || !_link.fresh(t, _cfg.board) ||
            v.timestamp < _epoch || v.timestamp <= slot.value.timestamp)
            return false;
        slot = {v, t};
        return true;
    }
    Settings _cfg;
    Time _start;
    bool _started{};
    uint64_t _epoch{}, _motor_epoch{};
    Sample<msg::XrceStatus> _link;
    Sample<msg::ActuatorArmed> _arm;
    Sample<msg::InputRc> _rc;
    Sample<msg::FailsafeStatus> _fs;
    Sample<msg::MotorFeedback> _feedback;
    Sample<msg::ThicknessStatus> _thickness;
    Sample<uint64_t> _frames;
    std::optional<Time> _stable;
    uint8_t _candidate{};
    MotorStatusEvaluator _motor;
};
} // namespace vehicle_status
