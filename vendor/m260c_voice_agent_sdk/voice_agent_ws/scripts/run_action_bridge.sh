#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd "${WS_DIR}/.." && pwd)"

export PYTHONPATH="${WS_DIR}/src/m260c_voice_agent${PYTHONPATH:+:${PYTHONPATH}}"
cd "${REPO_ROOT}"

exec python3 -m m260c_voice_agent.action_bridge --workspace "${WS_DIR}" "$@"
