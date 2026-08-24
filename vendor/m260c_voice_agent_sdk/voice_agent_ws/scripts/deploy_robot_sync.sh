#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"

TARGET="firefly@192.168.20.201"
DEST="~/ros/m260c_robot_runtime"
APPLY=0
DELETE=0
WITH_OFFLINE_SDK=0
USE_CONTROL=1

usage() {
  cat <<'USAGE'
Usage:
  voice_agent_ws/scripts/deploy_robot_sync.sh [options]

Options:
  --target USER@HOST      SSH target. Default: firefly@192.168.20.201
  --dest PATH             Remote deployment root. Default: ~/ros/m260c_robot_runtime
  --apply                 Upload for real. Without this, rsync runs as dry-run.
  --delete                Delete remote files that disappeared locally inside synced paths.
  --with-offline-sdk      Also sync m260c_offline_dev/src and m260c_offline_dev/scripts.
  --no-controlmaster      Disable SSH ControlMaster/ControlPersist options.
  -h, --help              Show this help.

The script never syncs api_key, logs, reports, recordings, build/install trees,
Android SDK/build output, local Codex state, or vendor res material.
USAGE
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --target)
      TARGET="${2:?--target requires USER@HOST}"
      shift 2
      ;;
    --dest)
      DEST="${2:?--dest requires PATH}"
      shift 2
      ;;
    --apply)
      APPLY=1
      shift
      ;;
    --delete)
      DELETE=1
      shift
      ;;
    --with-offline-sdk)
      WITH_OFFLINE_SDK=1
      shift
      ;;
    --no-controlmaster)
      USE_CONTROL=0
      shift
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      echo "Unknown option: $1" >&2
      usage >&2
      exit 2
      ;;
  esac
done

for cmd in ssh rsync; do
  if ! command -v "$cmd" >/dev/null 2>&1; then
    echo "$cmd is required" >&2
    exit 1
  fi
done

SSH_OPTS=(
  -o ServerAliveInterval=30
  -o ServerAliveCountMax=6
)

if [ "$USE_CONTROL" -eq 1 ]; then
  mkdir -p "${HOME}/.ssh"
  SSH_OPTS+=(
    -o ControlMaster=auto
    -o ControlPersist=4h
    -S "${HOME}/.ssh/m260c-%r@%h:%p"
  )
fi

RSYNC_ARGS=(
  -az
  --itemize-changes
  --human-readable
  --exclude=/.git/
  --exclude=/.agents/
  --exclude=/.codex/
  --exclude=/.vscode/
  --exclude=/api_key
  --exclude=/tmp/
  --exclude=/logs/
  --exclude=/res/
  --exclude=/android/.sdk/
  --exclude=/android/.sdk-win/
  --exclude=/android/.gradle/
  --exclude=/android/.debug.keystore
  --exclude=/android/local.properties
  --exclude=/android/build/
  --exclude=/android/app/build/
  --exclude=/voice_agent_ws/.cache/
  --exclude=/voice_agent_ws/build/
  --exclude=/voice_agent_ws/install/
  --exclude=/voice_agent_ws/log/
  --exclude=/voice_agent_ws/logs/
  --exclude=/voice_agent_ws/reports/
  --exclude=/voice_agent_ws/recordings/
  --exclude=/voice_agent_ws/guide_audio/
  --exclude=/voice_agent_ws/**/*.sqlite
  --exclude=/voice_agent_ws/**/*.sqlite3
  --exclude=/voice_agent_ws/**/*.db
  --exclude=/voice_agent_ws/**/*.pcm
  --exclude=/voice_agent_ws/**/*.log
  --exclude=/voice_agent_ws/config/*.bak.*
  --exclude=/m260c_offline_dev/build/
  --exclude=/m260c_offline_dev/install/
  --exclude=/m260c_offline_dev/log/
  --exclude=/m260c_offline_dev/logs/
  --exclude=/m260c_offline_dev/msc/
  --exclude=/m260c_offline_dev/recordings/
  --exclude='__pycache__/'
  --exclude='*.pyc'
)

if [ "$APPLY" -eq 0 ]; then
  RSYNC_ARGS+=(--dry-run)
fi

if [ "$DELETE" -eq 1 ]; then
  RSYNC_ARGS+=(--delete)
fi

SOURCES=(
  ".gitignore"
  "VOICE_AGENT_DEPLOYMENT.md"
  "api_key.example"
  "docs/"
  "voice_agent_ws/"
  "android/"
)

if [ "$WITH_OFFLINE_SDK" -eq 1 ]; then
  SOURCES+=(
    "m260c_offline_dev/src/"
    "m260c_offline_dev/scripts/"
  )
fi

printf -v DEST_Q '%q' "$DEST"
ssh "${SSH_OPTS[@]}" "$TARGET" "mkdir -p ${DEST_Q}"

SSH_REMOTE=(ssh "${SSH_OPTS[@]}")
printf -v SSH_REMOTE_Q '%q ' "${SSH_REMOTE[@]}"

cd "$REPO_ROOT"
rsync "${RSYNC_ARGS[@]}" -e "${SSH_REMOTE_Q% }" "${SOURCES[@]}" "${TARGET}:${DEST%/}/"

if [ "$APPLY" -eq 0 ]; then
  echo
  echo "Dry-run only. Add --apply to upload these files."
else
  echo
  echo "Deployment sync complete: ${TARGET}:${DEST%/}/"
fi
