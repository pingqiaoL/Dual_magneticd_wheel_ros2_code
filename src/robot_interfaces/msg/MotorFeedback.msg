# Generated from C board msg/MotorFeedback.msg.
# 四个物理槽位按 M0、M1、S0、S1 排列，空槽不压缩。
uint8 MAX_MOTORS=4
# 本次快照发布时间，单调时钟 us
uint64 timestamp
# 各槽最近一次成功解码时刻 us，0 表示尚无样本
uint64[4] timestamp_sample
# 配置 ID，不含控制模式偏移
uint16[4] motor_id
# 配置 FBID，0 表示兼容匹配
uint16[4] feedback_id
# CAN_*_PROTO，0 表示停用
int32[4] protocol
# rad
float32[4] position
# rad/s
float32[4] velocity
# 电机估算转矩 N·m
float32[4] torque
# MOS 温度 °C
float32[4] mos_temperature
# 线圈温度 °C
float32[4] coil_temperature
# 协议原始状态码
uint8[4] error
# 反馈年龄不超过 500 ms
bool[4] online
# 已配置电机数，等于 configured 中 true 的个数，含离线电机
uint8 count
# 本机型配置的物理槽，不按 count 截断数组
bool[4] configured
# 新鲜反馈已确认使能，离线或未确认时为 false
bool[4] enabled
