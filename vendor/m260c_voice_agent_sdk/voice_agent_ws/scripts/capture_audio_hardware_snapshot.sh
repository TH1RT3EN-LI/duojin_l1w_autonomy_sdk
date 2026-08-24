#!/usr/bin/env bash
set -euo pipefail

OUT_DIR="${1:-}"
if [ -z "$OUT_DIR" ]; then
  echo "Usage: capture_audio_hardware_snapshot.sh OUT_DIR" >&2
  exit 2
fi

mkdir -p "$OUT_DIR"

capture() {
  local name="$1"
  shift
  {
    printf '$'
    printf ' %q' "$@"
    printf '\n\n'
    "$@" 2>&1 || true
  } > "${OUT_DIR}/${name}.txt"
}

capture arecord_l arecord -l
capture aplay_l aplay -l
capture proc_asound_cards cat /proc/asound/cards
capture proc_asound_devices cat /proc/asound/devices

if command -v lsusb >/dev/null 2>&1; then
  capture lsusb lsusb
fi

if command -v powershell.exe >/dev/null 2>&1; then
  capture windows_power_state powershell.exe -NoProfile -Command \
    "Get-CimInstance Win32_Battery | Select-Object EstimatedChargeRemaining,BatteryStatus,PowerManagementSupported | Format-List; Get-CimInstance Win32_ComputerSystem | Select-Object PowerState | Format-List; powercfg /GETACTIVESCHEME"
  capture windows_usbipd_list powershell.exe -NoProfile -Command "usbipd list"
fi

for stream in /proc/asound/card*/stream*; do
  [ -e "$stream" ] || continue
  safe_name="$(printf '%s' "$stream" | sed 's#^/proc/asound/##; s#[^A-Za-z0-9_.-]#_#g')"
  capture "$safe_name" cat "$stream"
done

if command -v amixer >/dev/null 2>&1; then
  while IFS= read -r card; do
    [ -n "$card" ] || continue
    capture "amixer_card_${card}" amixer -c "$card"
  done < <(awk '/^[[:space:]]*[0-9]+[[:space:]]+\\[/ {print $1}' /proc/asound/cards 2>/dev/null)
fi

printf 'Snapshot: %s\n' "$OUT_DIR"
