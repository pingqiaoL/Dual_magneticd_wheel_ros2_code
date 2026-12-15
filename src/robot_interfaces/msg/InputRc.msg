# Generated from C board msg/InputRc.msg.
# SBUS 驱动发布给 rc_update 的原始遥控输入。
uint8 MAX_CHANNELS=16
uint8 SOURCE_UNKNOWN=0
uint8 SOURCE_SBUS=1
# 消息发布时间，单位微秒
uint64 timestamp
# 最近完整 SBUS 帧时间，单位微秒
uint64 timestamp_last_signal
# 16 路原始通道脉宽值
uint16[16] values
# 累计丢帧数量
uint32 lost_frame_count
# 累计有效帧数量
uint32 total_frame_count
# 信号强度，-1 表示接收机未提供
int16 rssi
# 当前有效通道数量
uint8 channel_count
# 输入协议来源
uint8 input_source
# 接收机明确报告 failsafe
bool rc_failsafe
# 超时未收到完整帧
bool rc_lost
# 当前帧带有丢帧标志
bool frame_lost
