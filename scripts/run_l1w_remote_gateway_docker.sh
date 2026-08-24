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

docker run --rm \
    --network host \
    --env-file "${ENV_FILE}" \
    "${IMAGE}"
