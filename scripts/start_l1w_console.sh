#!/usr/bin/env bash

set -euo pipefail

SCRIPT_PATH="$(readlink -f -- "${BASH_SOURCE[0]}")"
SCRIPT_DIR="$(cd -- "$(dirname -- "${SCRIPT_PATH}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
QT_ROOT="${L1W_QT_ROOT:-${HOME}/.local/opt/qt6-l1w/usr}"
MULTIARCH="$(gcc -print-multiarch)"
QT_LIBRARY_DIR="${QT_ROOT}/lib/${MULTIARCH}"
EXECUTABLE="${REPOSITORY_ROOT}/build/l1w-console/duojin_l1w_console"

if [[ ! -x "${EXECUTABLE}" ]]; then
    "${SCRIPT_DIR}/build_l1w_console.sh"
fi

export PATH="${QT_ROOT}/lib/qt6/bin:${PATH}"
export LD_LIBRARY_PATH="${QT_LIBRARY_DIR}${LD_LIBRARY_PATH:+:${LD_LIBRARY_PATH}}"
export QML2_IMPORT_PATH="${QT_LIBRARY_DIR}/qt6/qml${QML2_IMPORT_PATH:+:${QML2_IMPORT_PATH}}"

exec "${EXECUTABLE}" "$@"
