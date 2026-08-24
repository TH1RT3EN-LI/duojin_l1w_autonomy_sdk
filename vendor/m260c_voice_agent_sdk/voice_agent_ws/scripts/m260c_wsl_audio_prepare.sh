#!/usr/bin/env bash
set -euo pipefail

SCRIPT_DIR="$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)"
WS_DIR="$(cd -- "${SCRIPT_DIR}/.." && pwd)"
REPO_ROOT="$(cd -- "${WS_DIR}/.." && pwd)"
AUDIO_CONFIG="${WS_DIR}/config/audio.json"

DO_ATTACH=1
DO_RESET=0
RESET_REQUESTED=0
INCLUDE_SPEAKER=1
INCLUDE_SERIAL=0
RELEASE_WINDOWS_AUDIO=0
ELEVATE_IF_NEEDED=0
VERIFY_RECORD=1
VERIFY_PLAYBACK=1
WRITE_CONFIG=1
TIMEOUT_S=15
DISTRO=""

usage() {
  cat <<'USAGE'
Usage: m260c_wsl_audio_prepare.sh [options]

Prepare the WSL side for M260C voice-agent audio.

Default behavior:
  1. Call the Windows PowerShell usbipd auto-attach script.
  2. Wait for the M260C capture card to appear in `arecord -l`.
  3. Wait for the USB speaker/playback card to appear in `aplay -l`.
  4. Detect the correct ALSA capture and playback devices.
  5. Write voice_agent_ws/config/audio.json.
  6. Record a short probe WAV and play a short probe tone.

Options:
  --reset-usb       Legacy safe attach path. Does not detach already attached devices.
  --force-reset-usb Detach and re-attach endpoints. Use only when usbipd state is stale.
  --no-speaker      Do not attach or require the 0d8c:0012 USB speaker endpoint.
  --include-serial  Also attach the CH9102 serial endpoint.
  --release-windows-audio
                    Temporarily stop Windows Audio during usbipd attach. Requires elevated PowerShell.
  --elevate         Ask Windows UAC for elevated PowerShell when bind or Windows Audio release is needed.
  --no-attach       Do not call PowerShell/usbipd; only inspect WSL state.
  --no-write-config Do not update config/audio.json.
  --no-record-test  Skip the short arecord probe.
  --no-play-test    Skip the short aplay probe.
  --timeout SECONDS Wait time for ALSA card appearance. Default: 15.
  --distro NAME     Pass a WSL distribution name to usbipd attach.
  -h, --help        Show this help.

Notes:
  The M260C microphone endpoint and the companion USB speaker endpoint are
  separate USB devices. Full duplex testing and echo-cancellation validation
  require both `arecord -l` and `aplay -l` to show usable devices.
USAGE
}

log() {
  printf '[m260c-wsl-audio] %s\n' "$*"
}

have_cmd() {
  command -v "$1" >/dev/null 2>&1
}

print_state() {
  log "arecord -l:"
  arecord -l 2>&1 || true
  log "aplay -l:"
  aplay -l 2>&1 || true
  log "/dev/snd:"
  ls -la /dev/snd 2>&1 || true
  log "/proc/asound/cards:"
  cat /proc/asound/cards 2>/dev/null || true
}

capture_card_present() {
  arecord -l 2>/dev/null | grep -qE 'XFMDPV|XFM-DP|L6Microphone|Digital_Array_Mic|USB Audio'
}

playback_card_present() {
  aplay -l 2>/dev/null | grep -qE 'USB Audio Device|C-Media|USB Audio|Device'
}

detect_capture_device() {
  local line card_id dev_num
  line="$(arecord -l 2>/dev/null | grep -E 'card [0-9]+: (XFMDPV|L6Microphone)|XFM-DP|Digital_Array_Mic|USB Audio' | head -n 1 || true)"
  if [ -z "$line" ]; then
    return 1
  fi
  card_id="$(printf '%s\n' "$line" | sed -n 's/^card [0-9]\+: \([^ ]*\) .*/\1/p')"
  dev_num="$(printf '%s\n' "$line" | sed -n 's/.*device \([0-9]\+\):.*/\1/p')"
  if [ -z "$card_id" ] || [ -z "$dev_num" ]; then
    return 1
  fi
  printf 'hw:CARD=%s,DEV=%s\n' "$card_id" "$dev_num"
}

detect_playback_device() {
  local line card_id dev_num
  line="$(aplay -l 2>/dev/null | grep -E 'card [0-9]+: .*USB Audio Device|card [0-9]+: Device|C-Media|USB Audio' | head -n 1 || true)"
  if [ -z "$line" ]; then
    return 1
  fi
  card_id="$(printf '%s\n' "$line" | sed -n 's/^card [0-9]\+: \([^ ]*\) .*/\1/p')"
  dev_num="$(printf '%s\n' "$line" | sed -n 's/.*device \([0-9]\+\):.*/\1/p')"
  if [ -z "$card_id" ] || [ -z "$dev_num" ]; then
    return 1
  fi
  printf 'plughw:CARD=%s,DEV=%s\n' "$card_id" "$dev_num"
}

call_usbipd_attach() {
  if ! have_cmd powershell.exe; then
    log "powershell.exe not found in WSL PATH; cannot call usbipd automatically."
    return 1
  fi

  local ps_script
  if ! ps_script="$(stage_powershell_script)"; then
    log "Could not stage or resolve the PowerShell usbipd script."
    return 1
  fi
  local args=(-NoProfile -ExecutionPolicy Bypass -File "$ps_script")
  if [ "$DO_RESET" -eq 1 ]; then
    args+=(-Reset)
  fi
  if [ "$INCLUDE_SPEAKER" -eq 0 ]; then
    args+=(-NoSpeaker)
  fi
  if [ "$INCLUDE_SERIAL" -eq 1 ]; then
    args+=(-IncludeSerial)
  fi
  if [ "$RELEASE_WINDOWS_AUDIO" -eq 1 ]; then
    args+=(-ReleaseWindowsAudio)
  fi
  if [ "$ELEVATE_IF_NEEDED" -eq 1 ]; then
    args+=(-ElevateIfNeeded)
  fi
  if [ -n "$DISTRO" ]; then
    args+=(-Distro "$DISTRO")
  fi
  log "Calling Windows usbipd auto-attach."
  powershell.exe "${args[@]}"
}

stage_powershell_script() {
  local source_script="${SCRIPT_DIR}/m260c_usbipd_auto_attach.ps1"
  local dest=""
  dest="$(powershell.exe -NoProfile -Command '[IO.Path]::Combine($env:TEMP, "m260c_usbipd_auto_attach.ps1")' 2>/dev/null | tr -d '\r')" || dest=""
  if [ -n "$dest" ]; then
    if powershell.exe -NoProfile -Command '$path=$args[0]; $content=[Console]::In.ReadToEnd(); Set-Content -LiteralPath $path -Value $content -Encoding UTF8' "$dest" < "$source_script" >/dev/null 2>&1; then
      printf '%s\n' "$dest"
      return 0
    fi
  fi

  if have_cmd wslpath; then
    wslpath -w "$source_script"
    return 0
  fi

  printf '[m260c-wsl-audio] Could not stage to Windows TEMP and wslpath is unavailable.\n' >&2
  return 1
}

wait_for_capture_card() {
  local deadline now
  deadline=$((SECONDS + TIMEOUT_S))
  while [ "$SECONDS" -le "$deadline" ]; do
    if capture_card_present; then
      return 0
    fi
    sleep 1
  done
  return 1
}

wait_for_playback_card() {
  local deadline
  deadline=$((SECONDS + TIMEOUT_S))
  while [ "$SECONDS" -le "$deadline" ]; do
    if playback_card_present; then
      return 0
    fi
    sleep 1
  done
  return 1
}

write_audio_config() {
  local capture_device="$1"
  local playback_method="$2"
  local playback_device="$3"
  python3 - "$AUDIO_CONFIG" "$capture_device" "$playback_method" "$playback_device" <<'PY'
import json
import sys
from pathlib import Path

path = Path(sys.argv[1])
capture_device = sys.argv[2]
playback_method = sys.argv[3]
playback_device = sys.argv[4]

data = json.loads(path.read_text(encoding="utf-8"))
data["alsa_device"] = capture_device
playback = data.setdefault("playback", {})
playback["method"] = playback_method
playback["alsa_device"] = playback_device or playback.get("alsa_device", "default")
path.write_text(json.dumps(data, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
PY
}

record_probe() {
  local capture_device="$1"
  local output="/tmp/m260c_wsl_probe.wav"
  log "Recording 2-second probe: $output"
  arecord -D "$capture_device" -d 2 -c 1 -r 16000 -f S16_LE -t wav "$output"
  file "$output" 2>/dev/null || true
}

play_probe() {
  local playback_device="$1"
  local output="/tmp/m260c_playback_probe.wav"
  log "Generating playback probe: $output"
  python3 - "$output" <<'PY'
import math
import struct
import sys
import wave

path = sys.argv[1]
sample_rate = 24000
duration_s = 0.4
frequency = 880.0
amplitude = 0.25
with wave.open(path, "wb") as wav_file:
    wav_file.setnchannels(1)
    wav_file.setsampwidth(2)
    wav_file.setframerate(sample_rate)
    frames = bytearray()
    for i in range(int(sample_rate * duration_s)):
        sample = int(32767 * amplitude * math.sin(2 * math.pi * frequency * i / sample_rate))
        frames.extend(struct.pack("<h", sample))
    wav_file.writeframes(bytes(frames))
PY
  log "Playing probe through ${playback_device}"
  aplay -D "$playback_device" "$output"
}

while [ "$#" -gt 0 ]; do
  case "$1" in
    --reset-usb)
      RESET_REQUESTED=1
      ;;
    --force-reset-usb)
      DO_RESET=1
      ;;
    --no-speaker)
      INCLUDE_SPEAKER=0
      VERIFY_PLAYBACK=0
      ;;
    --include-serial)
      INCLUDE_SERIAL=1
      ;;
    --release-windows-audio)
      RELEASE_WINDOWS_AUDIO=1
      ;;
    --elevate)
      ELEVATE_IF_NEEDED=1
      ;;
    --no-attach)
      DO_ATTACH=0
      ;;
    --no-write-config)
      WRITE_CONFIG=0
      ;;
    --no-record-test)
      VERIFY_RECORD=0
      ;;
    --no-play-test)
      VERIFY_PLAYBACK=0
      ;;
    --timeout)
      shift
      TIMEOUT_S="${1:-}"
      ;;
    --distro)
      shift
      DISTRO="${1:-}"
      ;;
    -h|--help)
      usage
      exit 0
      ;;
    *)
      usage >&2
      exit 2
      ;;
  esac
  shift
done

if ! have_cmd arecord || ! have_cmd aplay; then
  log "Missing ALSA tools. Install them with: sudo apt-get install -y alsa-utils"
  exit 1
fi

if [ "$DO_ATTACH" -eq 1 ]; then
  if [ "$RESET_REQUESTED" -eq 1 ]; then
    log "--reset-usb is now a safe attach/verify path and will not detach working devices."
    log "Use --force-reset-usb only when usbipd reports Attached but WSL cannot recover the device."
  fi
  call_usbipd_attach || true
fi

if ! wait_for_capture_card; then
  print_state
  log "No M260C capture card appeared in WSL."
  log "If usbipd showed the endpoint attached, check the WSL kernel has CONFIG_SND_USB_AUDIO and CONFIG_USBIP_VHCI_HCD enabled."
  log "First retry without reset: ${SCRIPT_DIR}/m260c_wsl_audio_prepare.sh --elevate"
  log "Only if usbipd state is stale, try: ${SCRIPT_DIR}/m260c_wsl_audio_prepare.sh --force-reset-usb --elevate"
  exit 1
fi

capture_device="$(detect_capture_device)"
playback_method="alsa"
playback_device=""

if [ "$INCLUDE_SPEAKER" -eq 1 ]; then
  if ! wait_for_playback_card; then
    print_state
    log "No USB speaker/playback card appeared in WSL."
    log "The companion 0d8c:0012 USB Audio Device must be attached for local ALSA playback and echo-cancellation validation."
    log "If it is still Not shared in usbipd list, retry from WSL with:"
    log "  ${SCRIPT_DIR}/m260c_wsl_audio_prepare.sh --elevate --release-windows-audio"
    exit 1
  fi
  playback_device="$(detect_playback_device)"
else
  playback_method="windows"
  playback_device="default"
fi

log "Detected capture device: ${capture_device}"
log "Detected playback method: ${playback_method}"
log "Detected playback device: ${playback_device}"

if [ "$WRITE_CONFIG" -eq 1 ]; then
  write_audio_config "$capture_device" "$playback_method" "$playback_device"
  log "Updated ${AUDIO_CONFIG}"
fi

if [ "$VERIFY_RECORD" -eq 1 ]; then
  record_probe "$capture_device"
fi

if [ "$VERIFY_PLAYBACK" -eq 1 ]; then
  play_probe "$playback_device"
fi

print_state
log "Ready. Start live voice agent with:"
log "  ${WS_DIR}/scripts/run_voice_agent.sh --audio-source alsa"
