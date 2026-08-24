#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
REPOSITORY_ROOT="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
IMAGE="${DUOJIN_ANDROID_BUILDER_IMAGE:-duojin-l1w-android-builder}"
BASE_IMAGE="${DUOJIN_QT_ANDROID_IMAGE:-stateoftheartio/qt6:6.8-android-aqt}"

docker build \
    --build-arg "QT_ANDROID_IMAGE=${BASE_IMAGE}" \
    --file "${REPOSITORY_ROOT}/Dockerfile.android-builder" \
    --tag "${IMAGE}" \
    "${REPOSITORY_ROOT}"

mkdir -p "${REPOSITORY_ROOT}/build/l1w-android-remote"
mkdir -p "${REPOSITORY_ROOT}/build/l1w-android-gradle-cache"

docker run --rm \
    --volume "${REPOSITORY_ROOT}:/home/user/project" \
    --volume "${REPOSITORY_ROOT}/build/l1w-android-gradle-cache:/home/user/.gradle" \
    --workdir /home/user/project \
    "${IMAGE}" \
    sh -lc 'qt-cmake src/duojin_l1w_android_remote \
        -B build/l1w-android-remote -G Ninja -DCMAKE_BUILD_TYPE=Release \
        && cmake --build build/l1w-android-remote --parallel \
        && cmake --build build/l1w-android-remote --target apk'

find "${REPOSITORY_ROOT}/build/l1w-android-remote" -type f -name '*.apk' -print

SIGNING_DIR="${REPOSITORY_ROOT}/build/l1w-android-signing"
KEYSTORE="${DUOJIN_ANDROID_KEYSTORE:-${SIGNING_DIR}/retroid-pocket-4-dev.jks}"
PASSWORD_FILE="${SIGNING_DIR}/keystore.password"
UNSIGNED_APK="${REPOSITORY_ROOT}/build/l1w-android-remote/android-build/build/outputs/apk/release/android-build-release-unsigned.apk"
SIGNED_APK="${REPOSITORY_ROOT}/build/l1w-android-remote/L1W-Remote-Retroid-Pocket-4.apk"

mkdir -p "${SIGNING_DIR}"
if [[ -n "${DUOJIN_ANDROID_KEYSTORE_PASSWORD:-}" ]]; then
    KEYSTORE_PASSWORD="${DUOJIN_ANDROID_KEYSTORE_PASSWORD}"
elif [[ -f "${PASSWORD_FILE}" ]]; then
    KEYSTORE_PASSWORD="$(<"${PASSWORD_FILE}")"
else
    umask 077
    KEYSTORE_PASSWORD="$(openssl rand -hex 24)"
    printf '%s\n' "${KEYSTORE_PASSWORD}" > "${PASSWORD_FILE}"
fi

if [[ ! -f "${KEYSTORE}" ]]; then
    docker run --rm \
        --env "KEYSTORE_PASSWORD=${KEYSTORE_PASSWORD}" \
        --volume "${REPOSITORY_ROOT}:/home/user/project" \
        --workdir /home/user/project \
        "${IMAGE}" \
        keytool -genkeypair -noprompt \
            -keystore "/home/user/project/${KEYSTORE#"${REPOSITORY_ROOT}/"}" \
            -storepass:env KEYSTORE_PASSWORD \
            -keypass:env KEYSTORE_PASSWORD \
            -alias duojin-l1w-remote-dev \
            -keyalg RSA -keysize 4096 -validity 10000 \
            -dname "CN=DuoJin L1W Remote Development, O=DuoJin Robotics, C=CN"
fi

docker run --rm \
    --env "KEYSTORE_PASSWORD=${KEYSTORE_PASSWORD}" \
    --volume "${REPOSITORY_ROOT}:/home/user/project" \
    --workdir /home/user/project \
    "${IMAGE}" \
    sh -lc '/opt/android-sdk/build-tools/34.0.0/apksigner sign \
        --ks "/home/user/project/'"${KEYSTORE#"${REPOSITORY_ROOT}/"}"'" \
        --ks-pass env:KEYSTORE_PASSWORD --key-pass env:KEYSTORE_PASSWORD \
        --out "/home/user/project/'"${SIGNED_APK#"${REPOSITORY_ROOT}/"}"'" \
        "/home/user/project/'"${UNSIGNED_APK#"${REPOSITORY_ROOT}/"}"'" \
        && /opt/android-sdk/build-tools/34.0.0/apksigner verify --verbose \
        "/home/user/project/'"${SIGNED_APK#"${REPOSITORY_ROOT}/"}"'"'

printf 'Installable APK: %s\n' "${SIGNED_APK}"
