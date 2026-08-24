#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"

MATRIX="${WS_DIR}/config/baseline_calibration.tsv"
PROMPTS="${REPO_ROOT}/m260c_offline_dev/recordings/command_samples/20260702_154827_core/manifest.tsv"
OUT_ROOT="${WS_DIR}/recordings/baseline_calibration"
RUN_ID="$(date +%Y%m%d_%H%M%S)"
CASE=""
FACTOR=""
SITE_LABEL=""
DRY_RUN=0
YES=0
NO_ANALYZE=0

usage() {
  cat <<'USAGE'
Usage: m260c_record_baseline_calibration.sh [options]

Record controlled baseline-calibration cases. Unlike the environment matrix,
this script keeps the physical setup fixed and varies only recording-process
parameters such as ALSA device alias, window length, countdown, and operator
flow. Use it to decide whether historical quality differences came from
software capture procedure or room/placement acoustics.

Options:
  --matrix PATH     Calibration TSV. Default: config/baseline_calibration.tsv.
  --prompts PATH    Prompt manifest TSV. Default: 20260702 core command manifest.
  --out-root DIR    Output root. Default: voice_agent_ws/recordings/baseline_calibration.
  --run-id ID       Run id. Default: timestamp.
  --case ID         Run one case_id.
  --factor NAME     Run one factor group, e.g. control, device_alias, duration, timing, room.
  --site LABEL      Run cases whose site_label matches LABEL.
  --yes             Do not pause for case setup confirmation.
  --no-analyze      Record only; skip analysis and summary.
  --dry-run         Print actions without recording.
  -h, --help        Show help.

Recommended first pass:
  scripts/m260c_record_baseline_calibration.sh --site same_room

Then repeat only the room reference in the other room:
  scripts/m260c_record_baseline_calibration.sh --case room_reference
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
    --case)
      shift; CASE="${1:-}"
      ;;
    --factor)
      shift; FACTOR="${1:-}"
      ;;
    --site)
      shift; SITE_LABEL="${1:-}"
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

RUN_DIR="${OUT_ROOT}/${RUN_ID}"
MANIFEST="${RUN_DIR}/manifest.tsv"
SNAPSHOT_DIR="${RUN_DIR}/hardware_snapshot"

mkdir -p "$RUN_DIR"
cp "$MATRIX" "${RUN_DIR}/baseline_calibration.tsv"
"${SCRIPT_DIR}/capture_audio_hardware_snapshot.sh" "$SNAPSHOT_DIR" >/dev/null

python3 - "$RUN_DIR" "$WS_DIR" "$MATRIX" "$PROMPTS" "$CASE" "$FACTOR" "$SITE_LABEL" <<'PY'
import hashlib, json, os, socket, subprocess, sys
from datetime import datetime
from pathlib import Path

run_dir = Path(sys.argv[1])
workspace = Path(sys.argv[2])
matrix = Path(sys.argv[3])
prompts = Path(sys.argv[4])
case_id = sys.argv[5]
factor = sys.argv[6]
site_label = sys.argv[7]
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
    "case": case_id,
    "factor": factor,
    "site_label": site_label,
    "matrix": str(matrix),
    "prompts": str(prompts),
    "audio_config_sha256": hashlib.sha256(audio_text.encode("utf-8")).hexdigest() if audio_text else "",
}
(run_dir / "run_meta.json").write_text(json.dumps(meta, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
PY

printf 'scenario_id\tcase_id\tfactor\tphase\tdistance_m\tangle_deg\tspeaker_mode\tnoise_mode\trobot_state\tvoice_style\tduration_sec\tcountdown_sec\tprompt_start\tprompt_end\tflow\trepeat\tprompt_index\tphrase\tdevice\tfile\tsite_label\tnotes\n' > "$MANIFEST"

mapfile -t CASES < <(python3 - "$MATRIX" "$CASE" "$FACTOR" "$SITE_LABEL" <<'PY'
import csv, sys
matrix, only_case, only_factor, only_site = sys.argv[1], sys.argv[2], sys.argv[3], sys.argv[4]
with open(matrix, encoding="utf-8") as handle:
    rows = list(csv.DictReader(handle, delimiter="\t"))
for row in rows:
    if only_case and row.get("case_id") != only_case:
        continue
    if only_factor and row.get("factor") != only_factor:
        continue
    if only_site and row.get("site_label") != only_site:
        continue
    print("\t".join(row.get(key, "") for key in [
        "case_id", "factor", "device", "duration_sec", "countdown_sec",
        "repeats", "prompt_start", "prompt_end", "flow", "site_label", "distance_m",
        "angle_deg", "speaker_mode", "noise_mode", "notes"
    ]))
PY
)

if [ "${#CASES[@]}" -eq 0 ]; then
  echo "No calibration cases matched the filters." >&2
  exit 1
fi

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

echo "[m260c-baseline] run_dir=$RUN_DIR cases=${#CASES[@]} prompts=${#PROMPT_ROWS[@]}"

for case_row in "${CASES[@]}"; do
  IFS=$'\t' read -r case_id factor device duration_sec countdown_sec repeats prompt_start prompt_end flow site_label distance_m angle_deg speaker_mode noise_mode notes <<< "$case_row"
  case_dir="${RUN_DIR}/${case_id}"
  mkdir -p "$case_dir"

  echo
  echo "=== Baseline case: $case_id ==="
  echo "factor=$factor device=$device duration=${duration_sec}s countdown=${countdown_sec}s repeats=$repeats prompts=${prompt_start}-${prompt_end} flow=$flow"
  echo "site=$site_label distance=${distance_m}m angle=${angle_deg}deg speaker=$speaker_mode noise=$noise_mode"
  echo "notes=$notes"
  if [ "$YES" -ne 1 ]; then
    read -r -p "Set the SAME physical setup unless site_label changes, then press Enter..."
  fi

  prompt_count=0
  for prompt_row in "${PROMPT_ROWS[@]}"; do
    prompt_count=$((prompt_count + 1))
    if [ "$prompt_start" -gt 0 ] && [ "$prompt_count" -lt "$prompt_start" ]; then
      continue
    fi
    if [ "$prompt_end" -gt 0 ] && [ "$prompt_count" -gt "$prompt_end" ]; then
      break
    fi
    prompt_index="${prompt_row%%$'\t'*}"
    phrase="${prompt_row#*$'\t'}"
    for repeat in $(seq 1 "$repeats"); do
      repeat_id="$(printf '%02d' "$repeat")"
      wav="${case_dir}/${case_id}_${prompt_index}_r${repeat_id}.wav"
      echo
      echo "[$case_id $prompt_index r$repeat_id] $phrase"
      if [ "$flow" != "continuous" ] && [ "$YES" -ne 1 ]; then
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
        echo "DRY RUN: arecord -D '$device' -d '$duration_sec' -c 1 -r 16000 -f S16_LE -t wav '$wav'"
      else
        arecord -D "$device" -d "$duration_sec" -c 1 -r 16000 -f S16_LE -t wav "$wav"
      fi
      printf '%s\t%s\t%s\tbaseline\t%s\t%s\t%s\t%s\ttabletop\tnormal\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\t%s\n' \
        "$case_id" "$case_id" "$factor" "$distance_m" "$angle_deg" "$speaker_mode" "$noise_mode" \
        "$duration_sec" "$countdown_sec" "$prompt_start" "$prompt_end" "$flow" "$repeat_id" "$prompt_index" "$phrase" "$device" \
        "$wav" "$site_label" "$notes" >> "$MANIFEST"
    done
  done
done

if [ "$DRY_RUN" -eq 0 ] && [ "$NO_ANALYZE" -eq 0 ]; then
  "${SCRIPT_DIR}/analyze_audio_quality.py" "$RUN_DIR" --manifest "$MANIFEST" --out "${RUN_DIR}/quality_all"
  "${SCRIPT_DIR}/summarize_audio_experiments.py" "$RUN_DIR" --out "${RUN_DIR}/summary"
fi

echo "[m260c-baseline] done: $RUN_DIR"
