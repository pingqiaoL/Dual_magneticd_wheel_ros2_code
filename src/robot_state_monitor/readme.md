# 整机状态监视

在运行中的 ROS 容器内执行：

```bash
source /workspace/install/setup.bash
ros2 run robot_state_monitor robot_state_monitor
```

默认每 1000 ms 打印一组状态。按 Ctrl+C 结束。改了源码目录下的 YAML 时，可直接传 `--ros-args -p config_file:=/workspace/src/robot_state_monitor/config/monitor.yaml`。

| 观察项 | 含义 |
| --- | --- |
| C 板测厚机构 | 升降阶段、SF 档位、推杆状态和就绪周期 |
| 遥控器 | SBUS、摇杆、开关、失控保护。板端须发布对应 XRCE 话题。RSSI 为 -1 表示接收链未提供信号强度。 |
| 测厚原始值和放行值 | 未收到、无效或 2500 ms 未更新时显示 `value=0` 并保留状态标记。终端兜底值只用于显示。 |
| MK32 数传与 RTSP 图传 | 串口、对端活动、帧计数、RTSP 客户端和应用丢帧 |

`config/monitor.yaml` 的 `print_period_ms` 决定打印周期。`sources` 为每个来源设置 `name`、`topic`、`type` 和 `fields`，可选 `qos`、`stale_ms` 和 `zero_fields`。`diagnostic_name` 选中诊断条目，`values.<键>` 读取诊断键值。话题类型见 [ROS 接口](../../docs/reference/ROS接口与参数.md)。

## C 板会话与电机反馈

- /cboard/xrce_status 目标 5 Hz。800 ms 未更新时显示未知。连接成功只代表 XRCE 会话建立，不代表车辆可用。
- /cboard/motor_feedback 目标 10 Hz。按 M0、M1、S0、S1 固定顺序遍历 configured，仅打印配置槽，汇总在线与确认使能台数。count 为已配置数，允许中间空槽。达妙反馈码 1 且在线才确认使能，离线或未收到样本时状态未知。更换消息版本后请配套升级 C 板和 ROS 接口并重启订阅者。单槽无有效反馈或整条消息超过 500 ms 均不沿用旧读数。状态码为协议原始值。
- 测试命令（在加载工作区的容器中）为 `python3 src/robot_state_monitor/test/test_monitor.py`。两个测试发布话题已重映射至 /monitor_test/。
