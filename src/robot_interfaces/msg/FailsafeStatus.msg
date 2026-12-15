# Generated from C board msg/FailsafeStatus.msg.
# Failsafe只发布故障检测结果，不携带或转发控制目标。 状态发布时间，微秒
uint64 timestamp
# true表示RC输入无效或已经超时
bool active
