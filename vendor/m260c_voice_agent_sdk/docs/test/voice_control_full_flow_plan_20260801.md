# M260C Voice Control Full Flow Test Plan (2026-08-01)

## 摘要

This is the main acceptance plan for the Android-facing HTTP control path. It verifies guide playback, dialogue mode, conflicts, stop behavior, recovery, and evidence requirements while keeping all audio work on the WSL or robot industrial-PC side.

## Goal

Verify that the Android-facing HTTP interface can drive the actual voice-module functions:

1. Render guide scene buttons from `/guide/scenes`.
2. Play selected scenic guide narration through `/guide/play`.
3. Start and stop live dialogue mode through `/voice/dialogue/toggle` or start/stop endpoints.
4. Show a useful status bar from `/voice/status`.
5. Recover cleanly from conflicts, repeated taps, stop requests, and network/service restarts.

The command-line simulator is the required Android stand-in for this phase. It must be used against the HTTP service, not against Python backend internals.

Android and the CLI simulator are control/status clients only. They send button-equivalent HTTP requests and display state. They do not handle microphone data, speaker output, VAD, Qwen audio streams, or guide audio files; all audio work stays on the WSL/robot industrial-PC side with the configured M260C microphone and USB speaker.

## Preconditions

- M260C microphone and the external speaker are physically connected to the Windows host.
- WSL can see the selected ALSA capture and playback devices after running the existing prepare script.
- `voice_agent_ws/config/audio.json` points to the correct capture device and playback device.
- Guide scene audio exists under `voice_agent_ws/site_content/guide_audio/`.
- DashScope/Qwen credentials are available before dialogue-mode tests.
- The tester is ready to speak into the M260C for bounded live dialogue acceptance.

## Phase 1: Interface-Only Dry Run

Purpose: prove Android/CLI request and state behavior without touching audio hardware.

Commands:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/generate_control_service_acceptance_report.sh --embedded-http
```

Expected evidence:

- Report status is `ok`.
- `http_health=ok`.
- `http_scenes_and_status=ok`.
- `audio_ready_count=3`.
- `http_control_flow=ok`.

Latest passing evidence:

- `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`
- Full unit suite: `PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests`, latest known result `Ran 115 tests ... OK`.

## Phase 2: WSL/Windows/Android Network Smoke

Purpose: prove Android can reach the WSL/robot-side service over the same network path.

Start dry-run service:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

From WSL:

```bash
curl http://127.0.0.1:8765/health
curl http://127.0.0.1:8765/guide/scenes
```

From Windows or Android:

```text
GET http://<WSL_IP>:8765/health
GET http://<WSL_IP>:8765/guide/scenes
```

Expected result:

- Android/Windows receives JSON, not HTML/proxy output.
- `ok=true`.
- Scene count is 3.
- Every configured scene has `audio_ready=true`.

If Windows/Android cannot connect, check WSL IP, Windows firewall, and whether Android and Windows are on the same network.

## Phase 3: CLI Simulator Dry Run

Purpose: verify the command-line Android stand-in uses the same interface shape.

With the dry-run service still running:

```bash
scripts/run_voice_control_client.sh --command status
scripts/run_voice_control_client.sh --command scenes --json
scripts/run_voice_control_client.sh --command play --scene-id entrance
scripts/run_voice_control_client.sh --command toggle-dialogue --max-turns 2 --max-seconds 60 --force
scripts/run_voice_control_client.sh --command stop-all
```

Interactive mode:

```bash
scripts/run_voice_control_client.sh --base-url http://127.0.0.1:8765
```

Expected result:

- Pressing scene key `1`, `2`, or `3` sends `POST /guide/play`.
- Pressing `D` sends `POST /voice/dialogue/toggle`.
- Pressing `X` sends `POST /voice/stop`.
- The status bar changes between `idle`, `guide_playing`, and `dialogue_active`.
- Repeated stop requests remain successful and leave state `idle`.

## Phase 4: Real Guide Playback Through Interface

Purpose: prove the guide buttons play actual audio through the configured speaker.

Before starting, tell nearby people a guide WAV will be played. This test intentionally plays generated guide narration, not a user's private recording.

Prepare audio:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/m260c_wsl_audio_prepare.sh --elevate
scripts/run_voice_agent.sh --doctor
```

Start service without `--dry-run`:

```bash
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765
```

In another terminal:

```bash
scripts/run_voice_control_client.sh --command play --scene-id entrance
scripts/run_voice_control_client.sh --command status
scripts/run_voice_control_client.sh --command stop-guide
scripts/run_voice_control_client.sh --command play --scene-id main_exhibit
scripts/run_voice_control_client.sh --command stop-all
```

Pass criteria:

- The correct guide narration is heard from the expected speaker.
- `GET /voice/status` reports `guide_playing` during playback and returns to `idle` after playback or stop.
- `logs/control_service/events.jsonl` contains `guide_play_started` and either `guide_play_finished` or `guide_play_stopped`.
- No microphone or Qwen session is started during guide-only playback.

Fail criteria:

- Wrong speaker, no sound, distorted sound, or service returns `guide_audio_missing`.
- Status remains busy after stop.
- Playback blocks the HTTP service.

Partial evidence collected on 2026-08-01:

- `docs/test/voice_control_real_hardware_record_20260801.md`
- `voice_agent_ws/reports/guide_playback_acceptance/20260801_050151_710062/report.md`: `entrance` playback evidence is `ok`.
- `voice_agent_ws/reports/guide_playback_acceptance/20260801_052051_705913/report.md`: all-scene playback evidence is `ok`.
- `entrance` guide playback was triggered through `POST /guide/play` via the CLI simulator against a non-dry-run HTTP service.
- `main_exhibit` and `closing` were later triggered through the same HTTP/CLI path against a non-dry-run service.
- Control log recorded `guide_play_started` with `dry_run=false` and `guide_play_finished` with `returncode=0`.
- Post-playback status returned to `idle`.
- USB speaker `PCM` volume was later lowered to 30% for late-night testing.

Remaining Phase 4 work:

- Optionally repeat any scene at a normal daytime volume if subjective loudness/clarity must be judged.

## Phase 5: Live Dialogue Through Interface

Purpose: prove the Android-facing switch can start and stop live Qwen dialogue using the M260C microphone.

Before starting, tell the tester the microphone will be active. Use bounded values first.

Start service without `--dry-run`, then run:

```bash
scripts/run_voice_control_client.sh --command toggle-dialogue --max-turns 2 --max-seconds 60
```

During the 60 second window, speak two controlled turns into the M260C:

```text
第一轮：请简单介绍一下这里。
第二轮：停止。
```

Then query:

```bash
scripts/run_voice_control_client.sh --command status --json
scripts/run_voice_control_client.sh --command logs --json
```

If `last_session_path` is present, analyze it:

```bash
scripts/analyze_voice_session.sh --session <last_session_path> --require-qwen --min-turns 2
```

Pass criteria:

- Dialogue starts from the HTTP call and stops by `max_turns`, `max_seconds`, or explicit stop.
- The resulting session has at least 2 turns, Qwen events, assistant text/audio, and no error turns.
- The model does not speak Markdown/JSON; structured text remains in logs.
- After stop, status returns to `idle` and audio devices are released.

Fail criteria:

- Empty transcripts despite controlled speech.
- Assistant audio is not played or plays Markdown/JSON.
- Status remains `dialogue_active` after stop.
- The service process blocks or loses future requests.

Do not replace this phase with Android-side audio capture or audio upload. The acceptance target is specifically: Android/CLI sends a mode command, the backend opens the M260C microphone, Qwen dialogue runs, and the backend plays assistant audio through the configured speaker.

## Phase 6: Conflict And Recovery

Purpose: verify repeated taps and mutually exclusive audio modes.

Run the service without `--dry-run` only when the area is ready for playback. The same checks can be rehearsed with `--dry-run`.

Checks:

```bash
scripts/run_voice_control_client.sh --command play --scene-id entrance
scripts/run_voice_control_client.sh --command start-dialogue --max-turns 1 --max-seconds 30
scripts/run_voice_control_client.sh --command start-dialogue --max-turns 1 --max-seconds 30 --force
scripts/run_voice_control_client.sh --command play --scene-id closing
scripts/run_voice_control_client.sh --command play --scene-id closing --force
scripts/run_voice_control_client.sh --command stop-all
```

Expected result:

- Starting dialogue while guide playback is active returns `409 guide_playing` unless `force=true`.
- Playing guide while dialogue is active returns `409 dialogue_running` unless `force=true`.
- Force requests stop the current mode before starting the new one.
- `stop-all` always returns `idle`.

## Phase 7: Short Soak

Purpose: catch resource leaks and stale state.

Run 10-20 mixed operations from the CLI or Android:

- Play `entrance`, stop.
- Play `main_exhibit`, let it finish.
- Toggle dialogue with `max_turns=1/max_seconds=30`, speak one turn, let it stop.
- Repeat stop-all several times.

Pass criteria:

- No stale busy state.
- No stuck `aplay` or dialogue runner process.
- The service continues answering `/health` and `/voice/status`.
- Control logs are append-only and show the full sequence.

## Required Evidence For Completion

The interface portion is already evidenced by:

- `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`

The full hardware/function portion is not complete until these additional current reports or artifacts exist:

- A controlled speech hardware acceptance report after the devices are attached, or equivalent current live dialogue evidence.
- A current live Qwen session analysis or live acceptance report with `status=ok`.
- A `dialogue_http_acceptance` report proving dialogue mode was started through the Android HTTP control surface and produced an ok current Qwen session.
- A short soak note or report showing guide/dialogue/stop recovery through the interface.

The overall audit now contains dedicated HTTP path gates. Latest status:

- `voice_agent_ws/reports/goal_audit/20260801_052112/report.md`
- `guide_playback_through_http=ok`
- `entrance=ok`, `main_exhibit=ok`, `closing=ok`
- `voice_agent_ws/reports/dialogue_http_acceptance/20260801_050707_271479/report.md`
- `dialogue_mode_through_http=missing`
