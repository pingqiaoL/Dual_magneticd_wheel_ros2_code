# Gemini 335 的 USB 2.0 图传试验

试验日期为 2026-11-25。相机转接链路的实测 USB 速率为 480 Mbit/s，彩色口枚举支持 MJPEG 1280 × 720 @ 15 FPS。运行覆盖只改图像采集与编码帧率，RTSP 仍使用 8554/live，码率 6000 kbit/s。

## 复现实验

MJPEG 720p15 已合入正式默认配置。以下覆盖用于将来的对照复测，常规启动直接使用 `robot-ros2.service`。在 Orin 宿主机复测时，重启服务会短暂中断图传和数传。

```bash
cd /home/nvidia/robot_ros2
sudo install -D -m 0644 test/camera_delay_optimize/usb2/90-camera-usb2-test.conf \
  /run/systemd/system/robot-ros2.service.d/90-camera-usb2-test.conf
sudo systemctl daemon-reload
sudo systemctl restart robot-ros2.service
```

该覆盖在本次开机期间有效。MK32 的播放地址仍为 `rtsp://192.168.144.129:8554/live`。

## 试验结果

- Orin 本机通过图传 IP 解码 90 帧 H.264，分辨率 1280 × 720，实测 14.98 FPS。
- 移除本机测试播放器后，MK32 的 RTSP 连接仍在，服务端为 STREAMING。状态采样记录编码 1137 帧、应用丢帧 0、采集重连 0。
- C 板 UART 已连接，数传串口写入计数增加，错误计数为 0。
- MK32 实际显示和端到端延迟需现场观察。

## 结束试验

重启宿主机即可清除本次覆盖。也可以只删除这个试验配置，然后重启服务：

```bash
sudo rm -f /run/systemd/system/robot-ros2.service.d/90-camera-usb2-test.conf
sudo systemctl daemon-reload
sudo systemctl restart robot-ros2.service
```

结束实验后，服务读取正式 launch 配置。当前正式档位为 MJPEG 720p15。

