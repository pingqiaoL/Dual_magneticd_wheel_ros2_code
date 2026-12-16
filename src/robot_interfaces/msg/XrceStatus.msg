# Generated from C board msg/XrceStatus.msg.
# XRCE 会话状态，由现有客户端在全部 DDS 实体创建成功后发布。 C 板单调时钟，微秒
uint64 timestamp
# 当前会话已建立，接收端还须检查本地接收超时
bool connected
# 客户端本次运行成功建立的会话数
uint32 session_count
# 本会话连续未得到响应的 Agent 探测次数
uint32 missed_pings
