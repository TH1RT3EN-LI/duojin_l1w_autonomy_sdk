#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
ENV_FILE="${DUOJIN_GATEWAY_ENV_FILE:-${REPOSITORY_ROOT}/config/l1w-remote-gateway.env}"
GATEWAY_BINARY="${DUOJIN_GATEWAY_BINARY:-${REPOSITORY_ROOT}/build/l1w-remote-gateway/duojin_l1w_remote_gateway}"

if [[ ! -f "${ENV_FILE}" ]]; then
    echo "Missing ${ENV_FILE}. Copy config/l1w-remote-gateway.env.example and configure it." >&2
    exit 2
fi
if [[ ! -x "${GATEWAY_BINARY}" ]]; then
    echo "Missing gateway binary: ${GATEWAY_BINARY}" >&2
    exit 2
fi

set -a
source "${ENV_FILE}"
set +a

# The user service can start before NetworkManager has configured the SDK
# address. The vendor SDK does not recover from an initial bind failure.
python3 "${SCRIPT_DIR}/wait_l1w_gateway_network.py" \
    "${DUOJIN_SDK_LOCAL_IP:?DUOJIN_SDK_LOCAL_IP is required}" \
    "${DUOJIN_ROBOT_IP:-192.168.234.1}"

set +u
if [[ -f /opt/ros/humble/setup.bash ]]; then
    source /opt/ros/humble/setup.bash
fi
if [[ -f /opt/duojin-ros/setup.bash ]]; then
    source /opt/duojin-ros/setup.bash
elif [[ -f "${REPOSITORY_ROOT}/install/setup.bash" ]]; then
    source "${REPOSITORY_ROOT}/install/setup.bash"
fi
set -u

export DUOJIN_WORKFLOW_LAUNCHER="${DUOJIN_WORKFLOW_LAUNCHER:-${REPOSITORY_ROOT}/scripts/run_l1w_sensor_workflow.sh}"
if [[ ! -x "${DUOJIN_WORKFLOW_LAUNCHER}" ]]; then
    echo "Missing workflow launcher: ${DUOJIN_WORKFLOW_LAUNCHER}" >&2
    exit 2
fi

# The vendor robot-launch catalog starts Livox automatically at boot.  The
# handheld owns the sensor lifecycle, so restore the idle invariant before the
# gateway accepts commands.  Mapping/navigation will start the same managed egg
# on demand through run_l1w_sensor_workflow.sh.
if [[ "${DUOJIN_LIDAR_IDLE_STOP_ENABLED:-1}" == "1" ]]; then
    LIDAR_MANAGER="${DUOJIN_LIDAR_MANAGER:-robot-launch}"
    LIDAR_EGG="${DUOJIN_LIDAR_EGG:-driver-livox}"
    if command -v "${LIDAR_MANAGER}" >/dev/null 2>&1; then
        if ! timeout 15 "${LIDAR_MANAGER}" stop "${LIDAR_EGG}" >/dev/null 2>&1; then
            echo "Warning: unable to stop idle LiDAR egg ${LIDAR_EGG}" >&2
        fi
    else
        echo "Warning: LiDAR lifecycle manager is unavailable: ${LIDAR_MANAGER}" >&2
    fi
fi

DEPTH_STREAM_PID=""
GATEWAY_PID=""

cleanup() {
    if [[ -n "${GATEWAY_PID}" ]] && kill -0 "${GATEWAY_PID}" 2>/dev/null; then
        kill -TERM "${GATEWAY_PID}" 2>/dev/null || true
        wait "${GATEWAY_PID}" 2>/dev/null || true
    fi
    if [[ -n "${DEPTH_STREAM_PID}" ]] && kill -0 "${DEPTH_STREAM_PID}" 2>/dev/null; then
        kill -TERM "${DEPTH_STREAM_PID}" 2>/dev/null || true
        wait "${DEPTH_STREAM_PID}" 2>/dev/null || true
    fi
}
trap cleanup EXIT INT TERM

if [[ "${DUOJIN_DEPTH_STREAM_ENABLED:-1}" == "1" ]]; then
    if ! ros2 pkg prefix duojin_l1w_video_bridge >/dev/null 2>&1; then
        echo "Missing installed ROS package: duojin_l1w_video_bridge" >&2
        exit 2
    fi
    ros2 launch duojin_l1w_video_bridge depth_stream.launch.py \
        "depth_topic:=${DUOJIN_DEPTH_TOPIC:-/camera/camera/aligned_depth_to_color/image_raw}" \
        "color_topic:=${DUOJIN_COLOR_TOPIC:-/camera/camera/color/image_raw}" \
        "infra1_topic:=${DUOJIN_INFRA1_TOPIC:-/camera/camera/infra1/image_rect_raw}" \
        "infra2_topic:=${DUOJIN_INFRA2_TOPIC:-/camera/camera/infra2/image_rect_raw}" \
        "direct_realsense:=${DUOJIN_DEPTH_DIRECT_REALSENSE:-false}" \
        "listen_port:=${DUOJIN_DEPTH_STREAM_PORT:-46020}" \
        "maximum_width:=${DUOJIN_DEPTH_OUTPUT_WIDTH:-1280}" \
        "capture_width:=${DUOJIN_DEPTH_CAPTURE_WIDTH:-1280}" \
        "capture_height:=${DUOJIN_DEPTH_CAPTURE_HEIGHT:-720}" \
        "capture_fps:=${DUOJIN_DEPTH_CAPTURE_FPS:-6}" &
    DEPTH_STREAM_PID="$!"
fi

"${GATEWAY_BINARY}" &
GATEWAY_PID="$!"
set +e
wait "${GATEWAY_PID}"
GATEWAY_STATUS="$?"
set -e
exit "${GATEWAY_STATUS}"
