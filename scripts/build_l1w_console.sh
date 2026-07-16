#!/usr/bin/env bash

set -euo pipefail

SCRIPT_PATH="$(readlink -f -- "${BASH_SOURCE[0]}")"
SCRIPT_DIR="$(cd -- "$(dirname -- "${SCRIPT_PATH}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
QT_ROOT="${L1W_QT_ROOT:-${HOME}/.local/opt/qt6-l1w/usr}"
MULTIARCH="$(gcc -print-multiarch)"
QT_LIBRARY_DIR="${QT_ROOT}/lib/${MULTIARCH}"
BUILD_DIR="${REPOSITORY_ROOT}/build/l1w-console"

if [[ ! -f "${QT_LIBRARY_DIR}/cmake/Qt6/Qt6Config.cmake" ]]; then
    echo "Qt 6 was not found at ${QT_ROOT}" >&2
    exit 1
fi

export PATH="${QT_ROOT}/lib/qt6/bin:${PATH}"
export LD_LIBRARY_PATH="${QT_LIBRARY_DIR}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"

cmake --fresh \
    -S "${REPOSITORY_ROOT}/src/duojin_l1w_control_gui" \
    -B "${BUILD_DIR}" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="${QT_ROOT};${QT_LIBRARY_DIR}/cmake"

cmake --build "${BUILD_DIR}" --parallel

echo
echo "Built: ${BUILD_DIR}/duojin_l1w_console"
