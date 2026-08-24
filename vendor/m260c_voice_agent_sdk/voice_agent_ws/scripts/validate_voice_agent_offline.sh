#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"

export PYTHONPATH="${WS_DIR}/src/m260c_voice_agent:${PYTHONPATH:-}"

echo "== Unit tests =="
python3 -m unittest discover -s "${WS_DIR}/src/m260c_voice_agent/tests"

echo
echo "== Readiness check without hardware =="
python3 -m m260c_voice_agent.doctor --workspace "${WS_DIR}" --repo-root "${REPO_ROOT}" --skip-hardware

echo
echo "== Dry-run stop action =="
python3 -m m260c_voice_agent.runner --workspace "${WS_DIR}" --repo-root "${REPO_ROOT}" --dry-run --text "停止"

echo
echo "== Handoff bridge acceptance =="
python3 -m m260c_voice_agent.handoff_acceptance --workspace "${WS_DIR}"

echo
echo "== Vision acceptance =="
python3 -m m260c_voice_agent.vision_acceptance --workspace "${WS_DIR}" --repo-root "${REPO_ROOT}"

candidate_wavs=(
  "${REPO_ROOT}/m260c_offline_dev/recordings/command_samples/20260702_154827_core/004_r01.wav"
  "${WS_DIR}/recordings/quality_batch/20260708_184223/004_r01.wav"
)

for wav in "${candidate_wavs[@]}"; do
  if [ -f "$wav" ]; then
    echo
    echo "== WAV VAD replay: ${wav#$REPO_ROOT/} =="
    python3 -m m260c_voice_agent.runner --workspace "${WS_DIR}" --repo-root "${REPO_ROOT}" --wav "$wav"
    exit 0
  fi
done

echo
echo "No historical WAV sample found; skipped WAV VAD replay." >&2
