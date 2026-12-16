#!/usr/bin/env bash
# 在 Nano 上以普通用户执行，只有安装和管理 systemd 单元时请求 sudo。
set -Eeuo pipefail
cd "$(dirname "${BASH_SOURCE[0]}")/.."
docker compose -f compose.video.yaml config -q
systemd-analyze verify "$PWD/activate/robot-video.service"
sudo -v
sudo install -m 0644 activate/robot-video.service /etc/systemd/system/robot-video.service
sudo systemctl daemon-reload
if systemctl cat robot-video.path >/dev/null 2>&1; then
    sudo systemctl disable --now robot-video.path
fi
sudo systemctl enable robot-video.service
sudo systemctl restart robot-video.service
systemctl is-enabled robot-video.service
systemctl is-active robot-video.service
