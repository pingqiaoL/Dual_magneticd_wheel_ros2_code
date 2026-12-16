#!/usr/bin/env bash
set -Eeuo pipefail
cd /workspace
mkdir -p log
# 与单模块入口共用锁，避免重复采集。
exec 9>log/.read_thickness.lock
flock -n 9 || { echo '测厚入口已运行，请先释放采集锁。' >&2; exit 1; }
exec /usr/local/bin/robot-entrypoint ros2 launch measurement_manager runtime.launch.xml
