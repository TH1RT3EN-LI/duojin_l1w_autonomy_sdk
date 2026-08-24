# M260C Voice Control HTTP API Test Record (2026-08-01)

## 摘要

This document defines the shared HTTP contract for Android, the CLI simulator, and the 7447 browser remote. It is the control-plane contract only; microphone capture, speaker playback, Qwen Realtime, RAG, action safety, and logs remain on the robot-side service.

## Scope

This record defines the HTTP contract used by the Android 11 remote-control entry, the local command-line simulator, and the 7447 browser remote. The command-line simulator and browser remote must call the same HTTP endpoints as Android; they must not call Python backend methods directly.

Android is a control/status client only. It does not capture microphone audio, upload audio, play assistant audio, run VAD, or talk to DashScope/Qwen. Guide playback, M260C microphone capture, Qwen Realtime, assistant audio playback, action safety, and logs all stay on the WSL/robot industrial-PC side.

Latest verified contract report:

- `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`

Machine-readable contract:

- `docs/test/voice_control_http_api_contract_20260801.json`

The latest embedded HTTP dry-run report status is `ok`. It exercised health, scenes, status, guide play, guide/dialogue conflict, forced dialogue takeover, and stop-all through real HTTP on a temporary local port.

## Service

Run on WSL or the robot industrial PC:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765
```

Use `--dry-run` for Android UI development or interface testing that must not touch audio devices:

```bash
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

The Android base URL should be:

```text
http://<WSL_OR_ROBOT_IP>:8765
```

The local simulator default is:

```text
http://127.0.0.1:8765
```

The browser remote added on 2026-08-03 runs the same API and its static page on one public port:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447 --dry-run
```

Browser URL:

```text
http://<WSL_OR_ROBOT_IP>:7447/
```

## Response Envelope

Every JSON response contains:

```json
{
  "ok": true,
  "request_id": "client-or-server-generated-id",
  "response_timestamp": "2026-08-01T04:47:48+08:00"
}
```

Android may send `X-Request-ID`; the service echoes it. Errors always include a stable top-level `error_code`:

```json
{
  "ok": false,
  "error_code": "guide_playing",
  "error": {
    "code": "guide_playing",
    "message": "Stop guide playback before starting dialogue mode, or pass force=true."
  }
}
```

The client must make decisions from `ok`, HTTP status, `state`, and `error_code`, not from natural-language error text.

## Endpoints

`GET /health`

Returns service readiness, version, workspace path, `dry_run`, and guide scene count.

`GET /voice/status`

Returns the current state:

```json
{
  "ok": true,
  "state": "idle",
  "mode": "idle",
  "busy": false,
  "active_job": null,
  "active_scene_id": null,
  "dialogue_running": false,
  "guide_playing": false,
  "allowed_actions": {
    "play_guide": true,
    "stop_guide": false,
    "start_dialogue": true,
    "stop_dialogue": false,
    "force_takeover": false
  },
  "last_error": null,
  "error_code": null,
  "last_session_path": null
}
```

Android should poll this endpoint for the first version. A 500-1000 ms poll interval is sufficient.

`GET /guide/scenes`

Returns the guide button model:

```json
{
  "ok": true,
  "count": 3,
  "scenes": [
    {
      "id": "entrance",
      "title": "入口导览",
      "description": "进入场地后的第一段欢迎与总览说明。",
      "text": "欢迎来到机器狗导览...",
      "audio_file": "site_content/guide_audio/entrance.wav",
      "duration_s": 18,
      "tags": ["welcome"],
      "audio_ready": true
    }
  ]
}
```

Android should render one large button per scene. If `audio_ready=false`, disable the button or show a clear unavailable state.

`POST /guide/play`

Request:

```json
{"scene_id": "entrance", "force": false}
```

Default behavior:

- `200`: guide playback starts.
- `400 missing_scene_id`: request lacks a non-empty `scene_id`.
- `404 scene_not_found`: unknown scene ID.
- `409 dialogue_running`: dialogue mode is active. Android should ask for confirmation before retrying with `force=true`.
- `409 guide_audio_missing`: the configured audio file is missing.

`POST /guide/stop`

Stops guide playback. It is idempotent; stopping while idle still returns `200`.

`POST /voice/dialogue/start`

Request:

```json
{
  "force": false,
  "audio_source": "alsa",
  "max_turns": 0,
  "max_seconds": 0,
  "actions_config": ""
}
```

For Android, omit `audio_source` or send `"alsa"`; that means the backend captures from the configured M260C microphone. The existing `"tcp"` source is a backend lab/debug option and is not part of the Android audio design. Use bounded values for acceptance runs, for example `max_turns=2` and `max_seconds=60`.

Default behavior:

- `200`: dialogue mode starts.
- `400 invalid_dialogue_options`: invalid `audio_source`, negative bounds, or unsafe `actions_config`.
- `409 guide_playing`: guide playback is active. Android should ask for confirmation before retrying with `force=true`.
- `409 dialogue_running`: dialogue mode is already running.

`POST /voice/dialogue/stop`

Stops dialogue mode. It is idempotent.

`POST /voice/dialogue/toggle`

If dialogue is active, stops it. Otherwise starts dialogue with the same body accepted by `/voice/dialogue/start`. The response includes `action: "started"` or `action: "stopped"`.

`POST /voice/stop`

Stops both guide playback and dialogue mode. It is safe for an emergency stop/cleanup button.

`GET /logs/latest?limit=20`

Returns recent control events and the latest known voice session path for local debugging.

## Command-Line Simulator

Run the simulator after the service is running:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_client.sh --base-url http://127.0.0.1:8765
```

Non-interactive examples:

```bash
scripts/run_voice_control_client.sh --command status
scripts/run_voice_control_client.sh --command scenes --json
scripts/run_voice_control_client.sh --command play --scene-id entrance
scripts/run_voice_control_client.sh --command toggle-dialogue --max-turns 2 --max-seconds 60
scripts/run_voice_control_client.sh --command stop-all
```

Interactive key mapping:

- Scene keys `1`, `2`, `3`... call `POST /guide/play`.
- `D` calls `POST /voice/dialogue/toggle`.
- `G` calls `POST /guide/stop`.
- `X` calls `POST /voice/stop`.
- `L` calls `GET /logs/latest`.
- `R` refreshes status.
- `Q` exits.

## Current Evidence

- Full Python unit test suite passed on 2026-08-01:
  - Command: `PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests`
  - Latest known result after Web remote coverage: `Ran 115 tests ... OK`
- Machine-readable API contract acceptance passed against the current dry-run backend.
- Embedded HTTP dry-run acceptance passed: `status=ok`, `scene_count=3`, `audio_ready_count=3`, `final_state=idle`.
- Command-line Android simulator embedded HTTP dry-run acceptance passed:
  - `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`
  - Covered `health`, `scenes`, `status`, all scene button commands, `stop-guide`, dialogue toggle start/stop, status bar rendering, and `stop-all`.
- Android debug APK build passed with the local Gradle-free script:
  - Command: `cd /home/wuzg/ros/android && scripts/build_debug_apk.sh`
  - Output: `android/app/build/outputs/apk/debug/app-debug.apk`
  - Signature verification: v1/v2/v3 schemes reported `true`.
- Test guide audio exists:
  - `voice_agent_ws/site_content/guide_audio/entrance.wav`
  - `voice_agent_ws/site_content/guide_audio/main_exhibit.wav`
  - `voice_agent_ws/site_content/guide_audio/closing.wav`
- The guide WAV files are generated test narration using Windows SAPI `Microsoft Huihui Desktop`, 16 kHz, 16-bit mono PCM. They are suitable for interface and playback testing and can be replaced by formal recordings later.
- Live dialogue playback path separates `assistant_spoken_text` from `assistant_structured_text`; action/format text is logged and parsed, while playback uses the spoken stream. A guard suppresses assistant audio if the spoken transcript contains Markdown/JSON/XML/action markup, or if audio exists without a clean spoken transcript while structured markup is present.
