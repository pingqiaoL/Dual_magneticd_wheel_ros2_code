#!/usr/bin/env bash
set -euo pipefail

project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)
agent_root="$project_root/build/xrce_agent"
version=v2.4.3
mkdir -p "$agent_root"

if [[ ! -f "$agent_root/agent-src/CMakeLists.txt" ]]; then
    archive="$agent_root/Micro-XRCE-DDS-Agent-$version.tar.gz"
    curl -fsSL --retry 2 --connect-timeout 15 --max-time 240 \
        "https://codeload.github.com/eProsima/Micro-XRCE-DDS-Agent/tar.gz/refs/tags/$version" \
        -o "$archive"
    mkdir -p "$agent_root/agent-src"
    tar -xzf "$archive" -C "$agent_root/agent-src" --strip-components=1
fi

if [[ ! -f "$agent_root/spdlog-src/CMakeLists.txt" ]]; then
    archive="$agent_root/spdlog.tar.gz"
    if [[ ! -s "$archive" ]]; then
        curl -fsSL --retry 2 --connect-timeout 15 --max-time 240 \
            https://codeload.github.com/gabime/spdlog/tar.gz/refs/tags/v1.9.2 -o "$archive"
    fi
    mkdir -p "$agent_root/spdlog-src"
    tar -xzf "$archive" -C "$agent_root/spdlog-src" --strip-components=1
fi

docker run --rm --entrypoint bash --volume "$agent_root:/agent" --workdir /agent \
    magnetic-wheel-ros2-dev:jazzy -ec '
    source /opt/ros/jazzy/setup.bash
    cmake -S spdlog-src -B spdlog-build \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX=/agent/deps \
        -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DSPDLOG_BUILD_EXAMPLE=OFF
    cmake --build spdlog-build --parallel 2
    cmake --install spdlog-build
    cmake -S agent-src -B agent-build \
        -DUAGENT_SUPERBUILD=OFF -DUAGENT_P2P_PROFILE=OFF \
        -DUAGENT_USE_SYSTEM_FASTCDR=ON -DUAGENT_USE_SYSTEM_FASTDDS=ON \
        -DUAGENT_USE_SYSTEM_LOGGER=ON -DCMAKE_BUILD_TYPE=Release \
        -Dspdlog_DIR=/agent/deps/lib/cmake/spdlog -DCMAKE_PREFIX_PATH=/opt/ros/jazzy -DCMAKE_INSTALL_PREFIX=/agent/install
    cmake --build agent-build --parallel 2
    cmake --install agent-build
    '
