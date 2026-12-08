#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
ENV_FILE="${DUOJIN_GATEWAY_ENV_FILE:-${REPOSITORY_ROOT}/config/l1w-remote-gateway.env}"
IMAGE="${DUOJIN_GATEWAY_IMAGE:-duojin-l1w-remote-gateway}"

if [[ ! -f "${ENV_FILE}" ]]; then
    echo "Missing ${ENV_FILE}. Copy config/l1w-remote-gateway.env.example and set a private token." >&2
    exit 2
fi

docker build \
    --file "${REPOSITORY_ROOT}/Dockerfile.remote-gateway" \
    --tag "${IMAGE}" \
    "${REPOSITORY_ROOT}"

serial_args=()
if [[ -n "${DUOJIN_BATTERY_SERIAL_DEVICE:-}" ]]; then
    serial_args+=(--device "${DUOJIN_BATTERY_SERIAL_DEVICE}:${DUOJIN_BATTERY_SERIAL_DEVICE}:r"
                  --env "DUOJIN_BATTERY_SERIAL_DEVICE=${DUOJIN_BATTERY_SERIAL_DEVICE}")
fi

docker run --rm \
    "${serial_args[@]}" \
    --network host \
    --env-file "${ENV_FILE}" \
    "${IMAGE}"
