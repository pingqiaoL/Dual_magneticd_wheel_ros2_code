#!/usr/bin/env bash
set -Eeuo pipefail

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
cd "$project_root"
if [[ ! -r install/measurement_manager/share/measurement_manager/launch/runtime.launch.xml ]]; then
    echo '缺少 runtime.launch.xml，请先在 Jazzy 容器构建 measurement_manager。' >&2
    exit 1
fi

# USB 外设由各驱动自行重连。板载数传串口独占，联调容器释放后自动接管。
previous=''
while true; do
    reason=''
    if [[ ! -c /dev/ttyTHS0 ]]; then
        reason='等待板载数传串口 /dev/ttyTHS0'
    else
        containers=$(docker ps --format '{{.Names}}')
        while IFS= read -r name; do
            [[ -n $name && $name != robot_ros2_runtime ]] || continue
            if ! devices=$(docker inspect --format '{{range .HostConfig.Devices}}{{println .PathOnHost}}{{end}}' "$name"); then
                reason='容器列表变化，重新检查串口'
                break
            fi
            if grep -Fxq /dev/ttyTHS0 <<<"$devices"; then
                reason="等待 $name 释放 /dev/ttyTHS0"
                break
            fi
        done <<<"$containers"
        if [[ -z $reason ]] && fuser -s /dev/ttyTHS0; then
            reason='等待主机进程释放 /dev/ttyTHS0'
        fi
    fi
    [[ -n $reason ]] || break
    if [[ $reason != "$previous" ]]; then
        echo "$reason"
        previous=$reason
    fi
    sleep 3
done

exec /usr/bin/docker compose -f compose.runtime.yaml up \
    --no-build --force-recreate --exit-code-from runtime runtime
