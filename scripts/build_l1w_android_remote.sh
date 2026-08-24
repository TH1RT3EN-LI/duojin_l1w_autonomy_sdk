#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
SOURCE_DIR="${REPOSITORY_ROOT}/src/duojin_l1w_android_remote"
BUILD_DIR="${REPOSITORY_ROOT}/build/l1w-android-remote"

: "${QT_ANDROID_ROOT:?Set QT_ANDROID_ROOT to the Qt 6.8 android_arm64_v8a directory}"
: "${QT_HOST_ROOT:?Set QT_HOST_ROOT to the matching Qt 6.8 desktop directory}"
: "${ANDROID_SDK_ROOT:?Set ANDROID_SDK_ROOT to the Android SDK directory}"
: "${ANDROID_NDK_ROOT:?Set ANDROID_NDK_ROOT to Android NDK 26.1.10909125}"

"${QT_ANDROID_ROOT}/bin/qt-cmake" \
    -S "${SOURCE_DIR}" \
    -B "${BUILD_DIR}" \
    -G Ninja \
    -DQT_HOST_PATH="${QT_HOST_ROOT}" \
    -DANDROID_SDK_ROOT="${ANDROID_SDK_ROOT}" \
    -DANDROID_NDK_ROOT="${ANDROID_NDK_ROOT}" \
    -DCMAKE_BUILD_TYPE=Release

cmake --build "${BUILD_DIR}" --parallel
cmake --build "${BUILD_DIR}" --target apk

find "${BUILD_DIR}" -type f -name '*.apk' -print
