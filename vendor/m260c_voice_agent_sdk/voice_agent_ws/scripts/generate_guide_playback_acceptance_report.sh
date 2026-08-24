#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"

export PYTHONPATH="${WS_DIR}/src/m260c_voice_agent:${PYTHONPATH:-}"
exec python3 -m m260c_voice_agent.guide_playback_acceptance --workspace "${WS_DIR}" "$@"
