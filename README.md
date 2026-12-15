# 磁轮检测机器人 · Orin 上位机

ROS 2 Jazzy 在 Orin 的 Docker 容器中运行。上位机负责测厚仪采集、按 C 板就绪状态放行读数、MK32 数传和 RTSP 图传。

| 要做什么 | 文档入口 |
| --- | --- |
| 装环境、编译 | [开发环境](docs/guides/开发环境搭建.md) |
| 启动整机、单模块、XRCE Agent 或开机服务 | [启动说明](activate/README.md) |
| 理解数据流和源码布局 | [系统架构](docs/architecture/系统架构.md) |
| 检查设备、测厚读数或数传 | [设备接入](docs/reference/设备接入说明.md) · [测厚数传联调](docs/guides/测厚数传联调.md) |
| 排查相机、帧率或无画面 | [视频联调](docs/guides/摄像头与视频联调.md) |
| 查看话题、参数和整机状态 | [ROS 接口](docs/reference/ROS接口与参数.md) · [整机监视](src/robot_state_monitor/readme.md) |
| 跑测试、查历史记录 | [模块测试](docs/module_test.md) · [文档导航](docs/README.md) |

宿主机的 `/home/nvidia/robot_ros2` 映射为容器的 `/workspace`。联机启动顺序见[启动说明](activate/README.md)。已有开机服务运行时，可以直接进入运行容器查看状态。

```bash
docker exec -it robot_ros2_runtime bash
source /workspace/install/setup.bash
ros2 run robot_state_monitor robot_state_monitor
```
