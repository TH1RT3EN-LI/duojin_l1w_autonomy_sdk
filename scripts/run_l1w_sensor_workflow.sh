#!/usr/bin/env bash
set -euo pipefail

MODE="${1:-}"
if [[ "${MODE}" != "mapping" && "${MODE}" != "navigation" ]]; then
    echo "Usage: $0 mapping|navigation" >&2
    exit 2
fi

if [[ "${DUOJIN_LIDAR_ENABLED:-1}" != "1" ]]; then
    echo "LiDAR is disabled; ${MODE} requires LiDAR and IMU" >&2
    exit 3
fi

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
ROS_SETUP="${DUOJIN_ROS_SETUP:-/opt/ros/humble/setup.bash}"
WORKSPACE_SETUP="${DUOJIN_WORKSPACE_SETUP:-${REPOSITORY_ROOT}/install/setup.bash}"
if [[ ! -f "${ROS_SETUP}" || ! -f "${WORKSPACE_SETUP}" ]]; then
    echo "ROS or L1W workspace setup is unavailable" >&2
    exit 3
fi

set +u
source "${ROS_SETUP}"
source "${WORKSPACE_SETUP}"
set -u

LIDAR_MANAGER="${DUOJIN_LIDAR_MANAGER:-robot-launch}"
LIDAR_EGG="${DUOJIN_LIDAR_EGG:-driver-livox}"
SENSOR_LOCK="${DUOJIN_SENSOR_WORKFLOW_LOCK:-/tmp/duojin-l1w-sensor-workflow.lock}"

if ! command -v "${LIDAR_MANAGER}" >/dev/null 2>&1; then
    echo "LiDAR lifecycle manager is unavailable: ${LIDAR_MANAGER}" >&2
    exit 4
fi
if ! command -v flock >/dev/null 2>&1; then
    echo "flock is required for exclusive sensor ownership" >&2
    exit 5
fi

exec 9>"${SENSOR_LOCK}"
if ! flock -n 9; then
    echo "Another sensor-dependent workflow is already active" >&2
    exit 6
fi

WORKFLOW_PID=""
LIDAR_OWNED=false

cleanup() {
    trap - EXIT INT TERM
    if [[ -n "${WORKFLOW_PID}" ]]; then
        # ros2 launch may exit before one of its nodes.  Test the process group,
        # not only the launcher's PID, so an orphaned mapper cannot survive the
        # workflow teardown.
        kill -TERM -- "-${WORKFLOW_PID}" 2>/dev/null || true
        for _ in {1..10}; do
            kill -0 -- "-${WORKFLOW_PID}" 2>/dev/null || break
            sleep 0.2
        done
        if kill -0 -- "-${WORKFLOW_PID}" 2>/dev/null; then
            kill -KILL -- "-${WORKFLOW_PID}" 2>/dev/null || true
        fi
        wait "${WORKFLOW_PID}" 2>/dev/null || true
    fi
    if [[ "${LIDAR_OWNED}" == true ]]; then
        timeout 15 "${LIDAR_MANAGER}" stop "${LIDAR_EGG}" >/dev/null 2>&1 || true
    fi
}
trap cleanup EXIT
trap 'exit 143' INT TERM

export ROS_DOMAIN_ID="${DUOJIN_ROS_DOMAIN_ID:-24}"
export RMW_IMPLEMENTATION="${DUOJIN_RMW_IMPLEMENTATION:-rmw_zenoh_cpp}"

if ! pgrep -f '[l]ivox_driver/lib/livox_driver/livox_driver_node' >/dev/null; then
    timeout 15 "${LIDAR_MANAGER}" start "${LIDAR_EGG}"
fi
LIDAR_OWNED=true

if [[ "${MODE}" == "mapping" ]]; then
    setsid ros2 launch duojin_l1w_slam slam.launch.py rviz:=false &
else
    setsid ros2 launch duojin_l1w_bringup navigation.launch.py \
        "map_bundle:=${DUOJIN_NAVIGATION_MAP_BUNDLE:-/home/jszr/l1w-maps/default/current}" &
fi
WORKFLOW_PID="$!"

set +e
wait "${WORKFLOW_PID}"
WORKFLOW_STATUS="$?"
set -e
exit "${WORKFLOW_STATUS}"
