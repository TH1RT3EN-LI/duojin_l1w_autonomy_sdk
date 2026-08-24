# M260C Voice Control Real Hardware Record (2026-08-01)

## 摘要

This record captures the first non-dry-run hardware checks performed through the Android-facing HTTP control surface.

Current result:

- HTTP control service: works in non-dry-run mode.
- Guide playback through HTTP: passed for `entrance`.
- M260C capture/playback device visibility: passed in a non-sandbox process with the `audio` group.
- Passive microphone probe: link is ok; speech quality is unverified because no controlled speech was required.
- Live dialogue through HTTP: not run in this record.

## Hardware Visibility

Windows `usbipd list` showed both endpoints attached:

- `3-1 2207:0001 ADB Interface, Digital_Array_Mic`: `Attached`
- `2-2 0d8c:0012 USB Audio Device`: `Attached`

WSL ALSA enumeration in a non-sandbox process:

```text
arecord -l:
card 0: XFMDPV0018 [XFM-DP-V0.0.18], device 0: USB Audio [USB Audio]

aplay -l:
card 1: Device [USB Audio Device], device 0: USB Audio [USB Audio]
```

Important operational note: the normal sandbox shell did not have the refreshed supplemental `audio` group, while the non-sandbox process did. Real hardware tests should run in the non-sandbox context or after restarting the WSL login session so group membership is refreshed.

## Volume

The USB speaker mixer was lowered for late-night testing:

```text
amixer -c Device sget PCM:
Front Left: Playback 11 [30%] [-26.00dB] [on]
Front Right: Playback 11 [30%] [-26.00dB] [on]
```

No sound was played while changing this volume.

## Passive Hardware Acceptance

Report:

- `voice_agent_ws/reports/hardware_acceptance/20260801_045352/report.md`

Result:

- Status: `warn`
- Link status: `ok`
- Speech quality status: `unverified`
- Speech required: `false`

Interpretation:

The report proves that the configured M260C capture path can record a 3-second WAV and that ALSA capture/playback listings are available. It does not prove speech quality because the probe intentionally did not require someone to speak. Low RMS in this report is not treated as hardware failure.

## Non-Dry-Run Guide Playback Through HTTP

The control service was started without `--dry-run`:

```bash
scripts/run_voice_control_service.sh --host 127.0.0.1 --port 8765
```

The Android-equivalent CLI sent:

```bash
scripts/run_voice_control_client.sh --command play --scene-id entrance --base-url http://127.0.0.1:8765 --json
```

HTTP response:

- HTTP status: `200`
- `ok=true`
- `state=guide_playing`
- `scene.id=entrance`
- `scene.audio_ready=true`
- Process logs:
  - `voice_agent_ws/logs/control_service/guide_20260801_045432_527504.stdout.log`
  - `voice_agent_ws/logs/control_service/guide_20260801_045432_527504.stderr.log`

Control log evidence from `voice_agent_ws/logs/control_service/events.jsonl`:

```json
{"event":"guide_play_started","timestamp":"2026-08-01T04:54:32.528430+08:00","details":{"audio_file":"/home/wuzg/ros/voice_agent_ws/guide_audio/entrance.wav","dry_run":false,"request_id":"89bb6284292b4df6881afa6d130972f1","scene_id":"entrance","stderr_log":"/home/wuzg/ros/voice_agent_ws/logs/control_service/guide_20260801_045432_527504.stderr.log","stdout_log":"/home/wuzg/ros/voice_agent_ws/logs/control_service/guide_20260801_045432_527504.stdout.log"}}
{"event":"guide_play_finished","timestamp":"2026-08-01T04:55:12.301751+08:00","details":{"returncode":0,"scene_id":"entrance","stderr_tail":""}}
```

Post-playback status:

- `state=idle`
- `busy=false`
- `guide_playing=false`
- `dialogue_running=false`
- `last_error=null`

Pass judgment:

The service accepted an Android-equivalent HTTP guide playback request, launched the configured WAV through the configured ALSA playback path, observed `aplay` return code 0, and returned to `idle`.

Limit:

This record verifies only the `entrance` guide playback path. It does not prove all guide scenes were manually audibly checked.

Machine-readable follow-up reports:

- `voice_agent_ws/reports/guide_playback_acceptance/20260801_050151_710062/report.md`: `entrance` required, status `ok`.
- `voice_agent_ws/reports/guide_playback_acceptance/20260801_052051_705913/report.md`: all configured scenes required, status `ok`; `entrance`, `main_exhibit`, and `closing` all have non-dry-run HTTP playback evidence with `returncode=0`.

## Service Cleanup

After the playback/status/log checks, the background control service session was stopped with `Ctrl-C`. No guide playback, dialogue process, or `aplay` process remained active in the service state.

## Remaining Real-Function Tests

Still required before claiming the full voice module is complete:

- Controlled speech hardware acceptance or equivalent current live-session evidence.
- Live Qwen dialogue through `POST /voice/dialogue/toggle` with `max_turns=2` and `max_seconds=60`.
- Stop/restart recovery after live dialogue.
- Short soak mixing guide playback, dialogue toggle, conflicts, force takeover, and repeated stop-all.
- Real robot bridge/API execution evidence remains outside this Android control-surface test.
