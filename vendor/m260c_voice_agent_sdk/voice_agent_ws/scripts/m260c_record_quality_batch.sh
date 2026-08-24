#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"

PROMPTS="${REPO_ROOT}/m260c_offline_dev/recordings/command_samples/20260702_154827_core/manifest.tsv"
OUT_DIR="${WS_DIR}/recordings/quality_batch/$(date +%Y%m%d_%H%M%S)"
DURATION=3
REPEATS=1
DEVICE=""
COUNTDOWN=3
DRY_RUN=0

usage() {
  cat <<'USAGE'
Usage: m260c_record_quality_batch.sh [options]

Record a fixed M260C quality batch from WSL using the current ALSA capture device.
The script shows each phrase in the terminal, waits for Enter, records a fixed
window, then writes a manifest and quality metrics.

Options:
  --prompts PATH    TSV manifest with a phrase column. Default: offline_dev core manifest.
  --out DIR         Output directory. Default: voice_agent_ws/recordings/quality_batch/TIMESTAMP.
  --duration SEC    Recording window per phrase. Default: 3.
  --repeats N       Repeats per phrase. Default: 1.
  --device DEV      ALSA device. Default: config/audio.json alsa_device.
  --countdown SEC   Countdown before each recording starts. Default: 3.
  --dry-run         Print actions without recording.
  -h, --help        Show help.

Recommended conditions:
  - Keep the speaker silent during this batch.
  - Use a fixed distance and direction, e.g. 0.5 m facing the array.
  - Record one silent baseline by pressing Enter without speaking for the first prompt if needed.
USAGE
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --prompts)
      shift; PROMPTS="${1:-}"
      ;;
    --out)
      shift; OUT_DIR="${1:-}"
      ;;
    --duration)
      shift; DURATION="${1:-}"
      ;;
    --repeats)
      shift; REPEATS="${1:-}"
      ;;
    --device)
      shift; DEVICE="${1:-}"
      ;;
    --countdown)
      shift; COUNTDOWN="${1:-}"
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

mkdir -p "$OUT_DIR"
MANIFEST="${OUT_DIR}/manifest.tsv"
printf 'index\trepeat\tphrase\tdevice\tduration_sec\tfile\n' > "$MANIFEST"

mapfile -t ROWS < <(python3 - "$PROMPTS" <<'PY'
import csv, sys
path = sys.argv[1]
with open(path, encoding="utf-8") as handle:
    reader = csv.DictReader(handle, delimiter="\t")
    for row in reader:
        idx = row.get("index") or f"{reader.line_num-1:03d}"
        phrase = row.get("phrase") or row.get("text") or row.get("utterance") or ""
        if phrase:
            print(f"{idx}\t{phrase}")
PY
)

echo "[m260c-batch] device=$DEVICE duration=${DURATION}s repeats=$REPEATS out=$OUT_DIR"
echo "[m260c-batch] countdown=${COUNTDOWN}s"
echo "[m260c-batch] prompts=${#ROWS[@]} from $PROMPTS"

for row in "${ROWS[@]}"; do
  idx="${row%%$'\t'*}"
  phrase="${row#*$'\t'}"
  for repeat in $(seq 1 "$REPEATS"); do
    repeat_id="$(printf '%02d' "$repeat")"
    wav="${OUT_DIR}/${idx}_r${repeat_id}.wav"
    echo
    echo "[$idx r$repeat_id] $phrase"
    read -r -p "Press Enter, then speak after the countdown..."
    if [ "$COUNTDOWN" -gt 0 ]; then
      for second in $(seq "$COUNTDOWN" -1 1); do
        echo "  ${second}..."
        sleep 1
      done
    fi
    if [ "$DRY_RUN" -eq 1 ]; then
      echo "DRY RUN: arecord -D '$DEVICE' -d '$DURATION' -c 1 -r 16000 -f S16_LE -t wav '$wav'"
    else
      arecord -D "$DEVICE" -d "$DURATION" -c 1 -r 16000 -f S16_LE -t wav "$wav"
    fi
    printf '%s\t%s\t%s\t%s\t%s\t%s\n' "$idx" "$repeat_id" "$phrase" "$DEVICE" "$DURATION" "$wav" >> "$MANIFEST"
  done
done

if [ "$DRY_RUN" -eq 0 ]; then
  "${SCRIPT_DIR}/analyze_audio_quality.py" "$OUT_DIR" --manifest "$MANIFEST" --out "${OUT_DIR}/quality"
fi

echo "[m260c-batch] done: $OUT_DIR"
