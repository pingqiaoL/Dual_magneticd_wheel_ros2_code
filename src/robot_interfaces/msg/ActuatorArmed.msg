# Generated from C board msg/ActuatorArmed.msg.
# command发布的统一执行器安全状态；输出驱动不得自行解读遥控开关。 发布安全状态的时间，微秒
uint64 timestamp
# 已完成上电OFF检查且当前开关为ON
bool armed
# 当前遥控输入及开关映射有效；丢失不自动清除armed
bool valid
# NSH手动禁止输出
bool lockdown
# 本次上电尚未观察到有效关闭档
bool waiting_for_off
# 当前解锁周期开始时刻，C 板单调时钟 us，锁定为 0
uint64 armed_since
