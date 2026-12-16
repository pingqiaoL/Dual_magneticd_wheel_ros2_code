# video_streamer_transmission

VideoStreamerNode 订阅 `/camera/image_yuv`，检查 I420 布局与帧年龄后提交最新帧槽。工作线程按30 FPS取最新帧，x264编码并提供共享RTSP服务。输入不经BGR转换，不重复发送旧帧。

视频启动档位和码率见[启动说明](../../activate/README.md)。H.264 编码使用低延迟设置，appsrc 和编码前队列各保留一帧。

```bash
bash /workspace/activate/single_module/camera.sh
bash /workspace/activate/internal/stop_video.sh
```

`/video/set_enabled`只控制RTSP服务，完整停止需运行停止脚本。正式运行不再依赖test构建、计时探针或CAMERA_DELAY环境变量。

布局与验证边界见 [视频模块](../../docs/modules/视频模块.md)，命令见 [模块测试](../../docs/module_test.md)。

## RTSP 会话回收（图传-01）

视频工作线程每秒清理一次过期会话，未收到有效保活的会话按 60 秒超时及 GStreamer 额外宽限处理。播放器应带 Session 发送 GET_PARAMETER 等有效请求。控制连接断开时停止对应传输，允许其他客户端继续观看。TCP keepalive 和 TCP_USER_TIMEOUT 只配置在各 RTSP 控制连接上。

隔离回归在不映射硬件、网络设为 none 的 Jazzy 容器内运行。先加载最新工作区，在同一容器启动合成视频，再从另一终端执行测试。测试独占本机 UDP 31000～31011，约需 82 秒。

```bash
ros2 launch video_streamer_transmission video.launch.xml source_mode:=test rtsp_port:=18554 width:=320 height:=240
# 同一容器的另一终端
python3 test/rtsp_sessions.py
```

出现卡顿时对照 Nano 上的 `ss -tno`、网口发送带宽和 MK32 播放日志。现有 client_count 是控制连接数，不能单独证明 RTP 实际发送份数。
