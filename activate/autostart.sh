#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$project_root"

if [[ ! -r install/setup.bash ]]; then
    echo 'ROS 2 工作区尚未构建，请先在开发容器中编译。' >&2
    exit 1
fi

for device in /dev/ttyACM0 /dev/ttyTHS0; do
    if [[ ! -c $device ]]; then
        echo "设备尚未就绪：$device" >&2
        exit 1
    fi
done

exec /usr/bin/docker compose -f compose.runtime.yaml up \
    --no-build --force-recreate --exit-code-from runtime runtime
