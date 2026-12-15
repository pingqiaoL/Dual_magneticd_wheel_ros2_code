# Generated from C board msg/ManualControlSwitches.msg.
# rc_update 输出给上层控制模块的十二路开关状态。
uint8 POSITION_NONE=0
uint8 POSITION_ON=1
uint8 POSITION_MIDDLE=2
uint8 POSITION_OFF=3
uint8 SWITCH_COUNT=12
# 消息发布时间，单位微秒
uint64 timestamp
# 对应原始 SBUS 帧时间
uint64 timestamp_sample
# 十二路开关位置
uint8[12] positions
# 实际发布的开关数量
uint8 switch_count
# 三帧稳定且链路有效时为 true
bool valid
