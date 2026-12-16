#!/usr/bin/env bash
set -Eeuo pipefail
project_root=$(cd "$(dirname "${BASH_SOURCE[0]}")/../.." && pwd)
cd "${project_root}"
if [[ ${1:-} == --help || ${1:-} == -h ]]; then
  echo '用法: bash activate/single_module/camera.sh [video_source_mode:=camera|test] [video_device_path:=/dev/video-rgb]'
  echo '      [video_input_format:=MJPEG|YUYV|H264] [video_width:=1280] [video_height:=720]'
  echo '      [video_capture_frame_rate:=15] [video_frame_rate:=15] [video_keyframe_interval_frames:=10] [video_bitrate_kbps:=6000] [video_rtsp_port:=8554]'
  echo '宿主机/容器自适应。默认 Gemini 335 彩色流；测试图像必须显式指定 video_source_mode:=test。'
  echo '默认规格按摄像头枚举选择 720p30，否则使用 720p15；显式传采集规格可关闭自动选择。'
  echo '再次运行会先停止本工程旧的视频 launch，再按本次参数重新启动。'
  exit 0
fi
launch_arguments=()
for argument in "$@"; do
  [[ ${argument} == video_* ]] || { echo "视频参数必须以 video_ 开头: ${argument}" >&2; exit 2; }
  launch_arguments+=("${argument#video_}")
done
set -- "${launch_arguments[@]}"
for argument in "$@"; do
  case "${argument}" in
    source_mode:=camera|source_mode:=test|device_path:=/dev/*|input_format:=MJPEG|input_format:=YUYV|input_format:=H264) ;;
    width:=[0-9]*|height:=[0-9]*|frame_rate:=[0-9]*|capture_frame_rate:=[0-9]*|keyframe_interval_frames:=[0-9]*|bitrate_kbps:=[0-9]*|rtsp_port:=[0-9]*) ;;
    *) echo "不支持的参数: ${argument}" >&2; exit 2 ;;
  esac
done
# 只为默认摄像头模式自动选帧率；显式指定采集规格时直接使用传入参数。
default_capture_profile=true
for argument in "$@"; do
  case "${argument}" in
    source_mode:=test|device_path:=*|input_format:=*|width:=*|height:=*|frame_rate:=*|capture_frame_rate:=*)
      default_capture_profile=false ;;
  esac
done

# ENUM_FRAMEINTERVALS 只查询设备当前 USB 模式支持的帧率。
# 正式容器使用动态设备目录，开发容器保留原路径。
if [[ ${default_capture_profile} == true ]]; then
  probe_device=/dev/gemini335-rgb
  if [[ -f /.dockerenv || -f /run/.containerenv ]]; then
    probe_device=${ROBOT_VIDEO_DEVICE:-/dev/video-rgb}
  fi
  if LC_ALL=C v4l2-ctl --device "${probe_device}" --list-formats-ext 2>/dev/null |
    awk '
      /^[[:space:]]*\[[0-9]+\]:/ { mjpeg = ($0 ~ /\047MJPG\047/); mode = 0 }
      /Size:/ { mode = mjpeg && ($0 ~ /Discrete 1280x720[[:space:]]*$/) }
      mode && /\(30\.000 fps\)/ { has_30_fps = 1 }
      END { exit !has_30_fps }
    '; then
    # 先加默认参数，后面的显式码率和 GOP 仍可覆盖它们。
    set -- capture_frame_rate:=30 frame_rate:=30 bitrate_kbps:=4000 keyframe_interval_frames:=15 "$@"
    echo '视频自动选择 MJPEG 1280x720@30，H.264 默认 4000 kbit/s、GOP 15。'
  fi
fi

if [[ -n ${ROBOT_VIDEO_DEVICE:-} ]]; then
  # 用户显式传入的 device_path 排在后面，仍可覆盖默认设备。
  set -- "device_path:=${ROBOT_VIDEO_DEVICE}" "$@"
fi

mkdir -p log
# 串行处理重启，避免两个终端同时停止和启动视频。
exec 8>log/.video-restart.lock
flock -w 30 8 || { echo '另一个终端正在重启视频。' >&2; exit 1; }
bash "${project_root}/activate/internal/stop_video.sh"
exec 9>log/.video.lock
flock -w 20 9 || { echo '旧视频启动脚本尚未释放锁，请检查原终端。' >&2; exit 1; }
flock -u 8
exec 8>&-
if [[ -f /.dockerenv || -f /run/.containerenv ]]; then
  video_launch_pid=''
  cleanup_container()
  {
    local result=$?
    trap - EXIT INT TERM
    if [[ -n ${video_launch_pid} ]]; then
      bash "${project_root}/activate/internal/stop_launch_tree.sh" "${video_launch_pid}" || true
      wait "${video_launch_pid}" 2>/dev/null || true
    fi
    exit "${result}"
  }
  trap cleanup_container EXIT
  trap 'exit 130' INT
  trap 'exit 143' TERM
  setsid /usr/local/bin/robot-entrypoint ros2 launch video_streamer_transmission video.launch.xml "$@" &
  video_launch_pid=$!
  wait "${video_launch_pid}"
  exit 0
fi
docker info >/dev/null
container_id=$(docker compose ps --status running -q dev)
if [[ -z ${container_id} ]]; then
  docker compose up -d dev
  container_id=$(docker compose ps --status running -q dev)
fi
[[ -n ${container_id} ]] || { echo '开发容器没有运行。' >&2; exit 1; }
run_key="$$-${RANDOM}"
run_directory="${project_root}/log/.video-session-${run_key}"
container_directory="/workspace/log/.video-session-${run_key}"
mkdir "${run_directory}"
client_pid=''
cleanup()
{
  local result=$?
  trap - EXIT INT TERM
  : > "${run_directory}/cancel"
  docker exec "${container_id}" bash -c '
    if [[ -r "$1/pid" ]]; then
      read -r launch_pid < "$1/pid"
      if [[ ${launch_pid} =~ ^[0-9]+$ && -r /proc/${launch_pid}/environ ]] &&
         tr "\0" "\n" < "/proc/${launch_pid}/environ" | grep -Fxq "ROBOT_VIDEO_RUN=$2"; then
        kill -INT "${launch_pid}" 2>/dev/null || true
      fi
    fi
  ' bash "${container_directory}" "${run_key}" >/dev/null 2>&1 || true
  if [[ -n ${client_pid} ]]; then
    for ((attempt=0; attempt<100; ++attempt)); do
      kill -0 "${client_pid}" 2>/dev/null || break
      sleep 0.1
    done
    kill -TERM "${client_pid}" 2>/dev/null || true
    wait "${client_pid}" 2>/dev/null || true
  fi
  rm -f -- "${run_directory}/pid" "${run_directory}/cancel"
  rmdir -- "${run_directory}" 2>/dev/null || true
  exit "${result}"
}
trap cleanup EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
docker exec -e "ROBOT_VIDEO_RUN=${run_key}" "${container_id}" bash -c '
  set -e
  [[ ! -e "$1/cancel" ]] || exit 130
  printf "%s\n" "$$" > "$1/pid"
  [[ ! -e "$1/cancel" ]] || exit 130
  shift
  exec /usr/local/bin/robot-entrypoint ros2 launch video_streamer_transmission video.launch.xml "$@"
' bash "${container_directory}" "$@" &
client_pid=$!
wait "${client_pid}"
