#include "vehicle_status/VehicleStatusEvaluator.hpp"
#include <charconv>
namespace vehicle_status
{
void VehicleStatusEvaluator::reset_board()
{
    _arm = {};
    _rc = {};
    _fs = {};
    _feedback = {};
    _stable.reset();
    _motor = {};
}
void VehicleStatusEvaluator::accept(const msg::XrceStatus &v, Time t)
{
    if (!v.timestamp)
        return;
    if (_link.received && v.session_count == _link.value.session_count &&
        v.timestamp == _link.value.timestamp && v.connected == _link.value.connected)
        return;
    if (!_link.fresh(t, _cfg.board) || !v.connected || !_link.value.connected ||
        v.session_count != _link.value.session_count || v.timestamp < _link.value.timestamp)
    {
        reset_board();
        _epoch = _motor_epoch = v.timestamp;
    }
    _link = {v, t};
}
void VehicleStatusEvaluator::accept(const msg::ActuatorArmed &v, Time t)
{
    const bool change = _arm.value.armed_since != v.armed_since || _arm.value.armed != v.armed;
    if (store(_arm, v, t) && change)
    {
        _motor.reset_confirmation();
        _stable.reset();
    }
}
void VehicleStatusEvaluator::accept(const msg::MotorFeedback &v, Time t)
{
    const auto &old = _feedback.value;
    const bool had_config = _feedback.received.has_value();
    const bool change = v.configured != old.configured || v.motor_id != old.motor_id ||
                        v.feedback_id != old.feedback_id || v.protocol != old.protocol;
    if (!store(_feedback, v, t))
        return;
    if (change && had_config)
    {
        _motor_epoch = v.timestamp;
        _motor = {};
        _stable.reset();
    }
    _motor.observe(v);
}
void VehicleStatusEvaluator::accept(const Camera &v, Time t)
{
    for (const auto &entry : v.status)
    {
        if (entry.name != "camera_capture" || entry.level != entry.OK ||
            entry.message != "CAPTURING")
            continue;
        for (const auto &kv : entry.values)
        {
            if (kv.key != "captured_frames")
                continue;
            uint64_t frames{};
            const auto end = kv.value.data() + kv.value.size();
            auto parsed = std::from_chars(kv.value.data(), end, frames);
            if (parsed.ec != std::errc{} || parsed.ptr != end || !frames)
                break;
            if (frames != _frames.value)
                _frames = {frames, t};
            return;
        }
    }
    _frames = {};
}
Status VehicleStatusEvaluator::evaluate(Time now)
{
    Status s;
    s.cboard_connected = _link.fresh(now, _cfg.board) && _link.value.connected;
    const bool board = s.cboard_connected;
    const auto &rc = _rc.value;
    s.rc_connected =
        board && _rc.fresh(now, _cfg.rc) && rc.channel_count > 0 && rc.timestamp_last_signal &&
        rc.timestamp_last_signal <= rc.timestamp &&
        rc.timestamp - rc.timestamp_last_signal < static_cast<uint64_t>(_cfg.rc.count()) * 1000 &&
        !rc.rc_lost && !rc.rc_failsafe;
    const auto &a = _arm.value;
    s.arm_state_known =
        board && _arm.fresh(now, _cfg.arm) &&
        (a.armed ? (a.armed_since > 0 && a.armed_since <= a.timestamp) : a.armed_since == 0);
    s.armed = s.arm_state_known && a.armed;
    s.arm_valid = s.arm_state_known && a.valid;
    s.waiting_for_off = s.arm_state_known && a.waiting_for_off;
    s.lockdown = s.arm_state_known && a.lockdown;
    s.failsafe_active = !board || !_fs.fresh(now, _cfg.failsafe) || _fs.value.active;
    s.camera_connected = _frames.fresh(now, _cfg.camera);
    const auto &th = _thickness.value;
    s.thickness_connected = _thickness.fresh(now, _cfg.thickness) && th.port_open &&
                            th.communication_ready && th.connection_state == th.ONLINE;
    s.motor_feedback_fresh = board && _feedback.fresh(now, _cfg.motor);
    _motor.evaluate(s, _feedback.value, a.armed_since, a.timestamp, _motor_epoch, now, _cfg);
    auto &fault = s.chassis_fault_flags;
    if (!board)
        fault |= Status::BOARD_LOST;
    if (!s.rc_connected)
        fault |= Status::RC_LOST;
    if (!s.arm_valid)
        fault |= Status::ARM_INVALID;
    if (s.failsafe_active)
        fault |= Status::RC_FAILSAFE;
    if (s.lockdown)
        fault |= Status::OUTPUT_INHIBITED;
    if (!s.camera_connected)
        s.system_fault_flags |= Status::CAMERA_LOST;
    if (!s.thickness_connected)
        s.system_fault_flags |= Status::THICKNESS_LOST;
    s.fault_flags = fault | s.system_fault_flags;
    s.chassis_healthy = !fault && !s.waiting_for_off && (!s.armed || s.motors_ready);
    // 首次等待仅针对尚无输入的控制链，不让相机缺失掩盖失控、互锁或电机故障。
    _started = _started || now - _start >= _cfg.startup ||
               (_arm.received && _fs.received && _rc.received && _feedback.received);
    if (!_started)
        s.state = Status::INITIALIZING;
    else if (!board)
        s.state = Status::CBOARD_LOST;
    else if (s.lockdown)
        s.state = Status::LOCKDOWN;
    else if (!s.arm_valid || !s.rc_connected || s.failsafe_active)
        s.state = Status::FAILSAFE;
    else if (s.waiting_for_off)
        s.state = Status::WAITING_FOR_OFF;
    else if (fault)
        s.state = Status::FAULT;
    else if (!s.armed)
        s.state = s.system_fault_flags ? Status::STANDBY_NOT_READY : Status::STANDBY_READY;
    else if (!s.motors_ready)
        s.state = Status::ARMING;
    else
        s.state = s.system_fault_flags ? Status::FAULT : Status::RUNNING_READY;
    if (_candidate != s.state || !_stable)
    {
        _candidate = s.state;
        _stable = now;
    }
    if (now - *_stable < _cfg.recovery)
    {
        if (s.state == Status::STANDBY_READY)
            s.state = Status::STANDBY_NOT_READY;
        if (s.state == Status::RUNNING_READY)
            s.state = Status::ARMING;
    }
    s.standby_ready = s.state == Status::STANDBY_READY;
    s.vehicle_ready = s.state == Status::RUNNING_READY;
    return s;
}
} // namespace vehicle_status
