#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"

MATRIX="${WS_DIR}/config/recording_experiments.tsv"
PROMPTS="${REPO_ROOT}/m260c_offline_dev/recordings/command_samples/20260702_154827_core/manifest.tsv"
OUT_ROOT="${WS_DIR}/recordings/experiments"
RUN_ID="$(date +%Y%m%d_%H%M%S)"
DEVICE=""
PHASE="all"
SCENARIO=""
MAX_SCENARIOS=0
DRY_RUN=0
NO_ANALYZE=0
YES=0
NO_ENTER=0

usage() {
  cat <<'USAGE'
Usage: m260c_record_experiment_matrix.sh [options]

Run a controlled M260C recording experiment matrix. Each scenario records the
same prompt set while preserving distance, angle, speaker, noise, robot state,
voice style, device, and timing metadata in a single manifest.

Options:
  --matrix PATH       Scenario TSV. Default: config/recording_experiments.tsv.
  --prompts PATH      Prompt manifest TSV. Default: offline_dev core command samples.
  --out-root DIR      Output root. Default: voice_agent_ws/recordings/experiments.
  --run-id ID         Run id. Default: timestamp.
  --device DEV        ALSA device. Default: config/audio.json alsa_device.
  --phase NAME        Run one phase, e.g. baseline, angle, distance, noise, echo, robot. Default: all.
  --scenario ID       Run one exact scenario_id.
  --max-scenarios N   Limit number of scenarios after filtering. Default: all.
  --no-enter          Confirm each scenario once, then record all prompts continuously.
  --yes               Do not pause for scenario confirmation.
  --no-analyze        Record only; skip quality analysis and summary.
  --dry-run           Print actions without recording.
  -h, --help          Show help.

Recommended workflow:
  1. Run baseline first in a quiet room.
  2. Change only one physical variable per phase.
  3. Keep distance/angle measured and speaker volume fixed within a scenario.
  4. Run summarize_audio_experiments.py on the output root after several runs.
USAGE
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --matrix)
      shift; MATRIX="${1:-}"
      ;;
    --prompts)
      shift; PROMPTS="${1:-}"
      ;;
    --out-root)
      shift; OUT_ROOT="${1:-}"
      ;;
    --run-id)
      shift; RUN_ID="${1:-}"
      ;;
    --device)
      shift; DEVICE="${1:-}"
      ;;
    --phase)
      shift; PHASE="${1:-}"
      ;;
    --scenario)
      shift; SCENARIO="${1:-}"
      ;;
    --max-scenarios)
      shift; MAX_SCENARIOS="${1:-}"
      ;;
    --no-enter)
      NO_ENTER=1
      ;;
    --yes)
      YES=1
      ;;
    --no-analyze)
      NO_ANALYZE=1
      ;;
    --dry-run)
      DRY_RUN=1
      ;;
    -h|--help)
      usage; exit 0
      ;;
    *)
      usage >&2; exit 2
      ;;
  esac
  shift
done

if [ -z "$DEVICE" ]; then
  DEVICE="$(python3 - "${WS_DIR}/config/audio.json" <<'PY'
import json, sys
print(json.load(open(sys.argv[1], encoding="utf-8")).get("alsa_device", "hw:0,0"))
PY
)"
fi

RUN_DIR="${OUT_ROOT}/${RUN_ID}"
MANIFEST="${RUN_DIR}/manifest.tsv"

mkdir -p "$RUN_DIR"
cp "$MATRIX" "${RUN_DIR}/recording_experiments.tsv"

python3 - "$RUN_DIR" "$WS_DIR" "$MATRIX" "$PROMPTS" "$DEVICE" "$PHASE" "$SCENARIO" "$MAX_SCENARIOS" <<'PY'
import csv, hashlib, json, os, socket, subprocess, sys
from datetime import datetime
from pathlib import Path

run_dir = Path(sys.argv[1])
workspace = Path(sys.argv[2])
matrix = Path(sys.argv[3])
prompts = Path(sys.argv[4])
device = sys.argv[5]
phase = sys.argv[6]
scenario = sys.argv[7]
max_scenarios = int(sys.argv[8])
audio_path = workspace / "config" / "audio.json"
try:
    git_rev = subprocess.check_output(["git", "rev-parse", "--short", "HEAD"], text=True).strip()
except Exception:
    git_rev = ""
audio_text = audio_path.read_text(encoding="utf-8") if audio_path.exists() else ""
meta = {
    "created_at": datetime.now().astimezone().isoformat(),
    "host": socket.gethostname(),
    "user": os.environ.get("USER", ""),
    "git_rev": git_rev,
    "device": device,
    "phase": phase,
    "scenario": scenario,
    "matrix": str(matrix),
    "prompts": str(prompts),
    "audio_config_sha256": hashlib.sha256(audio_text.encode("utf-8")).hexdigest() if audio_text else "",
}
(run_dir / "run_meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
PY

printf 'scenario_id\tphase\tpriority\tdistance_m\tangle_deg\tspeaker_mode\tnoise_mode\trobot_state\tvoice_style\tduration_sec\tcountdown_sec\trepeat\tprompt_index\tphrase\tdevice\tfile\tnotes\n' > "$MANIFEST"

mapfile -t SCENARIOS < <(python3 - "$MATRIX" "$PHASE" "$SCENARIO" "$MAX_SCENARIOS" <<'PY'
import csv, sys
matrix, phase, scenario, max_scenarios = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
rows = []
with open(matrix, encoding="utf-8") as handle:
    for row in csv.DictReader(handle, delimiter="\t"):
        if phase != "all" and row.get("phase") != phase:
            continue
        if scenario and row.get("scenario_id") != scenario:
            continue
        rows.append(row)
rows.sort(key=lambda r: (int(r.get("priority") or 999), r.get("scenario_id", "")))
if max_scenarios > 0:
    rows = rows[:max_scenarios]
for row in rows:
    print("\t".join(row.get(key, "") for key in [
        "scenario_id", "phase", "priority", "distance_m", "angle_deg",
        "speaker_mode", "noise_mode", "robot_state", "voice_style",
        "duration_sec", "countdown_sec", "repeats", "notes"
    ]))
PY
)

mapfile -t PROMPT_ROWS < <(python3 - "$PROMPTS" <<'PY'
import csv, sys
with open(sys.argv[1], encoding="utf-8") as handle:
    reader = csv.DictReader(handle, delimiter="\t")
    for row in reader:
        idx = row.get("index") or f"{reader.line_num-1:03d}"
        phrase = row.get("phrase") or row.get("text") or row.get("utterance") or ""
        if phrase:
            print(f"{idx}\t{phrase}")
PY
)

echo "[m260c-experiment] run_dir=$RUN_DIR"
echo "[m260c-experiment] device=$DEVICE scenarios=${#SCENARIOS[@]} prompts=${#PROMPT_ROWS[@]}"

for scenario_row in "${SCENARIOS[@]}"; do
  IFS=$'\t' read -r scenario_id phase priority distance_m angle_deg speaker_mode noise_mode robot_state voice_style duration_sec countdown_sec repeats notes <<< "$scenario_row"
  scenario_dir="${RUN_DIR}/${scenario_id}"
  mkdir -p "$scenario_dir"

  echo
  echo "=== Scenario: $scenario_id ==="
  echo "phase=$phase priority=$priority distance=${distance_m}m angle=${angle_deg}deg speaker=$speaker_mode noise=$noise_mode robot=$robot_state voice=$voice_style"
  echo "duration=${duration_sec}s countdown=${countdown_sec}s repeats=$repeats"
  echo "notes=$notes"
  if [ "$YES" -ne 1 ]; then
    read -r -p "Set the physical scene exactly as above, then press Enter..."
  fi
  if [ "$NO_ENTER" -eq 1 ]; then
    echo "[m260c-experiment] no-enter mode: this scenario will run continuously after each countdown."
  fi

  for prompt_row in "${PROMPT_ROWS[@]}"; do
    prompt_index="${prompt_row%%$'\t'*}"
    phrase="${prompt_row#*$'\t'}"
    for repeat in $(seq 1 "$repeats"); do
      repeat_id="$(printf '%02d' "$repeat")"
      wav="${scenario_dir}/${scenario_id}_${prompt_index}_r${repeat_id}.wav"
      echo
      echo "[$scenario_id $prompt_index r$repeat_id] $phrase"
      if [ "$YES" -ne 1 ] && [ "$NO_ENTER" -ne 1 ]; then
        read -r -p "Press Enter, then speak after the countdown..."
      fi
      if [ "$countdown_sec" -gt 0 ]; then
        if [ "$DRY_RUN" -eq 1 ]; then
          echo "DRY RUN: countdown ${countdown_sec}s"
        else
          for second in $(seq "$countdown_sec" -1 1); do
            echo "  ${second}..."
            sleep 1
          done
        fi
      fi
      if [ "$DRY_RUN" -eq 1 ]; then
        echo "DRY RUN: arecord -D '$DEVICE' -d '$duration_sec' -c 1 -r 16000 -f S16_LE -t wav '$wav'"
      else
        arecord -D "$DEVICE" -d "$duration_sec" -c 1 -r 16000 -f S16_LE -t wav "$wav"
      fi
      printf '%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$scenario_id" "$phase" "$priority" "$distance_m" "$angle_deg" "$speaker_mode" "$noise_mode" \
        "$robot_state" "$voice_style" "$duration_sec" "$countdown_sec" "$repeat_id" "$prompt_index" \
        "$phrase" "$DEVICE" "$wav" "$notes" >> "$MANIFEST"
    done
  done
done

if [ "$DRY_RUN" -eq 0 ] && [ "$NO_ANALYZE" -eq 0 ]; then
  "${SCRIPT_DIR}/analyze_audio_quality.py" "$RUN_DIR" --manifest "$MANIFEST" --out "${RUN_DIR}/quality_all"
  "${SCRIPT_DIR}/summarize_audio_experiments.py" "$RUN_DIR" --out "${RUN_DIR}/summary"
fi

echo "[m260c-experiment] done: $RUN_DIR"
