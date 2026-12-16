#include "vehicle_status/VehicleStatusEvaluator.hpp"
namespace vehicle_status
{
void MotorStatusEvaluator::reset_confirmation()
{
    _transition.reset();
    _confirmed = false;
    _unexpected = 0;
}

// 每帧更新，避免定时器漏掉故障。静默和重复样本都不能消除故障。
void MotorStatusEvaluator::observe(const msg::MotorFeedback &m)
{
    for (size_t i = 0; i < m.configured.size(); ++i)
    {
        const auto bit = 1u << i;
        if (!m.configured[i] || !m.online[i] || !m.timestamp_sample[i] ||
            m.timestamp_sample[i] > m.timestamp)
            continue;
        if (m.protocol[i] == 1 && m.error[i] > 1)
        {
            _faults |= bit;
            _fault_sample[i] = m.timestamp_sample[i];
        }
        else if (m.protocol[i] == 1 && m.timestamp_sample[i] > _fault_sample[i])
        {
            _faults &= ~bit;
        }
    }
}
void MotorStatusEvaluator::evaluate(Status &s, const msg::MotorFeedback &m, uint64_t since,
                                    uint64_t arm_stamp, uint64_t epoch, Time now,
                                    const Settings &cfg)
{
    const bool known = s.arm_state_known;
    if (!known)
        reset_confirmation();
    if (known && (!_transition || _since != since))
    {
        reset_confirmation();
        _transition = now;
        _since = since;
        _lock_stamp = arm_stamp;
    }
    bool valid = s.motor_feedback_fresh && m.count > 0;
    bool confirmed = valid && s.armed && known;
    uint32_t configured = 0;
    if (s.motor_feedback_fresh)
    {
        for (size_t i = 0; i < m.configured.size(); ++i)
        {
            if (!m.configured[i])
                continue;
            ++s.motor_count;
            const auto bit = 1u << i;
            configured |= bit;
            valid = valid && m.protocol[i] > 0;
            const auto sample = m.timestamp_sample[i];
            if (!m.online[i] || !sample || sample > m.timestamp || m.timestamp - sample > 500000)
            {
                s.motor_offline_mask |= bit;
                confirmed = false;
                continue;
            }
            ++s.motor_online_count;
            if (m.enabled[i])
                ++s.motor_enabled_count;
            else
                s.motor_disabled_mask |= bit;
            if (sample < epoch || sample < since || !m.enabled[i])
                confirmed = false;
            // 用板端首个锁定快照作基准，不把锁定前的使能缓存当成失能失败。
            if (known && !s.armed && sample >= _lock_stamp)
            {
                if (!m.enabled[i])
                    _unexpected &= ~bit;
                else if (sample - _lock_stamp >= static_cast<uint64_t>(cfg.disable.count()) * 1000)
                    _unexpected |= bit;
            }
        }
    }
    s.motor_fault_mask = _faults & configured;
    s.motor_config_valid = valid && s.motor_count == m.count;
    s.motors_ready = confirmed && s.motor_config_valid && !s.motor_fault_mask;
    if (!s.motor_feedback_fresh)
        s.chassis_fault_flags |= Status::MOTOR_STREAM_LOST;
    else if (!s.motor_config_valid)
        s.chassis_fault_flags |= Status::MOTOR_CONFIG_ERROR;
    if (s.motor_fault_mask)
        s.chassis_fault_flags |= Status::MOTOR_ERROR;
    if (_unexpected & configured)
        s.chassis_fault_flags |= Status::UNEXPECTED_ENABLE;
    if (s.motors_ready)
        _confirmed = true;
    if (known && s.armed && !s.motors_ready && (_confirmed || now - *_transition >= cfg.enable))
        s.chassis_fault_flags |= Status::MOTOR_NOT_READY;
}
} // namespace vehicle_status
