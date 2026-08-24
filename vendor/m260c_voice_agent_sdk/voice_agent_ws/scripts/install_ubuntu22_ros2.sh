#!/usr/bin/env bash
set -euo pipefail

if ! command -v python3 >/dev/null 2>&1; then
  echo "python3 is required" >&2
  exit 1
fi

sudo apt-get update
sudo apt-get install -y \
  python3-pip \
  python3-venv \
  alsa-utils \
  portaudio19-dev \
  ffmpeg

python3 -m pip install --user --upgrade \
  websockets \
  sounddevice

if ! command -v colcon >/dev/null 2>&1; then
  python3 -m pip install --user --upgrade colcon-common-extensions
fi

echo "Install complete. Configure DASHSCOPE_API_KEY or ./api_key before non-dry-run use."
