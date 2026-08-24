#!/usr/bin/env bash

set -euo pipefail

SCRIPT_PATH="$(readlink -f -- "${BASH_SOURCE[0]}")"
SCRIPT_DIR="$(cd -- "$(dirname -- "${SCRIPT_PATH}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"

IMAGE="${DUOJIN_L1W_IMAGE:-duojin-l1w-console}"
CONFIG_DIR="${DUOJIN_L1W_CONFIG_DIR:-${XDG_CONFIG_HOME:-${HOME}/.config}/duojin-l1w}"
SCREENSHOT_DIR="${DUOJIN_L1W_SCREENSHOT_DIR:-${HOME}/Pictures/L1W Screenshots}"
XAUTH_FILE="${XAUTHORITY:-${HOME}/.Xauthority}"

DOCKER_VOLUMES=(
    -v /tmp/.X11-unix:/tmp/.X11-unix:ro
    -v "${XAUTH_FILE}:/tmp/.docker-xauthority:ro"
    -v "${CONFIG_DIR}:/config"
    -v "${SCREENSHOT_DIR}:/screenshots"
)

if [[ -d "${HOME}/.ssh" ]]; then
    DOCKER_VOLUMES+=( -v "${HOME}/.ssh:/ssh:ro" )
fi

mkdir -p "${CONFIG_DIR}" "${SCREENSHOT_DIR}"
if [[ ! -f "${CONFIG_DIR}/l1w-console.ini" ]]; then
    install -m 0644 \
        "${REPOSITORY_ROOT}/config/l1w-console.ini" \
        "${CONFIG_DIR}/l1w-console.ini"
fi

docker run --rm \
    --gpus all \
    --network host \
    --user "$(id -u):$(id -g)" \
    -e DISPLAY \
    -e XAUTHORITY=/tmp/.docker-xauthority \
    -e NVIDIA_DRIVER_CAPABILITIES=graphics,video,utility \
    "${DOCKER_VOLUMES[@]}" \
    "${IMAGE}"
