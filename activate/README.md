# 启动脚本

手动启动入口可在容器内运行，也可从 Orin 宿主机运行并自动进入开发容器。手动示例使用容器路径，宿主机对应路径为 `/home/nvidia/robot_ros2/activate/`。开机入口 `autostart.sh` 由宿主机 systemd 调用。

## 入口

| 文件 | 启动内容 | 接受参数 |
|---|---|---|
| `robot.sh` | 当前整机功能，调用组合入口 | 下表全部参数 |
| `autostart.sh` | 宿主机测厚自启动入口，检查测厚和数传串口 | 无 |
| `single_module/camera.sh` | 摄像头采集 + RTSP 视频传输 | `video_*` |
| `single_module/thickness.sh` | 测厚采集 + manager + 可选数传 | `thickness_*`、`telemetry_*`、`cboard_*` |
| `mix_module/camera_thickness.sh` | 同时运行上述两个模块 | 下表全部参数 |
| `internal/stop_video.sh` | 停止本工程当前视频 launch | 无，供入口内部调用 |
| `internal/stop_launch_tree.sh` | 按 PID 树结束本次进程 | 内部使用，不作为用户入口 |

正常测试步骤见 [模块测试](../docs/module_test.md)。启动脚本不自动编译。

## 参数

写法为 `名称:=值`。单模块、组合和总入口使用同一套名称；未指定时使用默认值。

| 参数 | 默认值 | 含义 / 可选值 |
|---|---|---|
| `video_source_mode` | `camera` | `camera` 为真实设备；`test` 为合成测试图，无需摄像头输入 |
| `video_device_path` | `/dev/video-rgb` | 容器内摄像头路径 |
| `video_input_format` | `MJPEG` | 输入格式：`MJPEG`、`YUYV`、`H264`，须设备支持 |
| `video_width` | `1280` | 图像宽度，像素 |
| `video_height` | `720` | 图像高度，像素 |
| `video_capture_frame_rate` | `15` | 摄像头采集帧率，FPS，须设备支持 |
| `video_frame_rate` | `15` | 编码输出目标帧率，FPS |
| `video_keyframe_interval_frames` | `10` | 最大关键帧间隔，编码帧数 |
| `video_bitrate_kbps` | `6000` | H.264 目标码率，kbit/s |
| `video_rtsp_port` | `8554` | RTSP TCP 监听端口 |
| `thickness_device_path` | `/dev/ttyACM0` | 容器内测厚仪路径 |
| `thickness_baud_rate` | `115200` | 测厚串口线路波特率 |
| `cboard_enabled` | `true` | 是否根据 C 板就绪状态转发测厚 |
| `cboard_ready_timeout_ms` | `300` | C 板 DDS 状态超时，单位 ms |
| `telemetry_enabled` | `true` | 是否启动数传节点：`true` / `false` |
| `telemetry_device_path` | `/dev/ttyTHS0` | 容器内数传串口路径 |
| `telemetry_baud_rate` | `115200` | 数传串口波特率，须与遥控器配置一致 |

表中视频参数为回退档。默认摄像头启动时，如果 V4L2 枚举支持 MJPEG 1280 × 720 @ 30 FPS，采集和编码自动选 30 FPS，默认 H.264 4000 kbit/s、GOP 15。显式传入设备、输入格式、分辨率或任一帧率时使用指定配置；只传码率或 GOP 可覆盖对应的自动档参数。

串口波特率允许：9600、19200、38400、57600、115200、230400、460800、921600。设备路径须已通过 `compose.yaml` 映射；传入新路径不会自动修改容器映射。

联机模式下，测厚管理节点在 C 板就绪时转发有效新读数。DDS 状态超时关闭转发，测厚仪继续采集。联机模式先单独启动 XRCE Agent。

在 Orin 工程根目录准备并启动 Agent。默认使用达妙串口 0 对应的 `/dev/ttyTHS1`（115200、8N1）。设备组由 `XRCE_SERIAL_GID` 指定，默认 20。

```bash
bash tools/build_xrce_agent.sh
docker compose -f compose.xrce.yaml up -d
docker compose -f compose.xrce.yaml logs -f xrce_agent
```

终端实时状态查看见[整机状态监视](../src/robot_state_monitor/readme.md)。

脚本将 `video_`、`thickness_` 参数映射到对应 XML launch 的参数。视频和设备默认值维护在 XML 中；脚本默认启用数传，直接运行测厚 XML 时其数传默认仍为关闭。流路径、超时等高级设置见 `src/video_streamer_transmission/config/video.yaml`，目前不作为脚本参数。

```bash
# 默认整机启动
bash /workspace/activate/robot.sh

# 同一参数名可用于单模块和整机入口
bash /workspace/activate/single_module/camera.sh video_bitrate_kbps:=8000
bash /workspace/activate/robot.sh video_bitrate_kbps:=8000

# 只采集、打印测厚，不启动数传
bash /workspace/activate/single_module/thickness.sh telemetry_enabled:=false cboard_enabled:=false
```

## 开机自启动

- `robot-ros2.service` 经 `autostart.sh` 启动 `robot_ros2_runtime`。正式入口 `runtime.launch.xml` 加载整车状态、测厚采集、测厚管理和 MK32 数传。板载数传口 `/dev/ttyTHS0` 必须存在。若其他运行容器已映射该串口，入口会等待释放，检查间隔 3 秒。USB 测厚仪可以缺席。
- `robot-video.service` 直接随系统启动，独立运行视频容器。新部署不启用旧的 `robot-video.path`。相机缺席时驱动重连，启动时不能枚举设备则沿用 720p15 默认配置。
- 宿主机 `/dev` 只读挂载到容器 `/dev/host`，分别允许读写 CDC ACM（166）或 V4L2（81）字符设备。正式入口使用 `/dev/host/ttyACM0`、`/dev/host/gemini335-rgb`。读写授权覆盖对应主设备号下的所有次设备。未配置测厚仪固定别名，枚举到其他编号时需另行处理。
- XRCE Agent 保持独立，继续使用 `/dev/ttyTHS1`。测厚放行仍检查 C 板就绪。终端监测按需启动。

首次部署前在 Jazzy 工作区重新构建 `measurement_manager` 及其依赖。在 Orin 宿主机执行以下命令。若正式业务服务已在运行且只更新视频配置，仅执行最后一行。视频服务会短暂重启。

```bash
cd /home/nvidia/robot_ros2
sudo install -m 0644 activate/robot-ros2.service /etc/systemd/system/
sudo systemctl daemon-reload
sudo systemctl enable --now robot-ros2.service
bash activate/install_video_service.sh
```

查看本次启动状态和日志

```bash
systemctl status robot-ros2.service robot-video.service --no-pager
docker ps
journalctl -b -u robot-ros2.service -u robot-video.service -n 40
```

若日志显示等待串口，先检查占用容器的联调任务。手动联调测厚前用 `sudo systemctl stop robot-ros2.service` 释放串口。手动联调图传前用 `sudo systemctl stop robot-video.service` 释放摄像头。联调结束后启动对应服务。禁止重复运行占用同一串口的数传节点。

## 退出与重复启动

- **Ctrl+C**：停止本次入口启动的节点。组合入口任一模块退出，会同时停止另一模块。
- 再次运行单独视频入口：先停止本工程旧视频，再使用新参数启动。
- 测厚或组合入口已运行：重复启动会报错，应先在原启动终端按 Ctrl+C，避免争用串口。
- 总入口和组合入口互为同一组功能，选择其中一个运行即可。
- OpenCV 查看窗口属于独立调试程序，按 Q / Esc 关闭，不影响上述模块。

旧 `tools/start_video.sh`、`tools/read_thickness.sh`、`tools/start_video_thickness.sh` 已迁移；新操作统一使用本目录入口。
