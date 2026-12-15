# Generated from C board msg/ManualControl.msg.
# rc_update 输出给上层控制模块的四轴手动输入。 消息发布时间，单位微秒
uint64 timestamp
# 对应原始 SBUS 帧时间
uint64 timestamp_sample
# 横滚输入，范围为 -1 到 1
float32 roll
# 俯仰输入，范围为 -1 到 1
float32 pitch
# 偏航输入，范围为 -1 到 1
float32 yaw
# 油门输入，范围为 -1 到 1
float32 throttle
# 三帧稳定且链路有效时为 true
bool valid
