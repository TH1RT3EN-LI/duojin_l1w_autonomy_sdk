# M260C Android-Equivalent Manual Dialogue Test (2026-08-01)

## 摘要

This operator procedure tests the Android-equivalent HTTP path with the CLI simulator while a human speaks into the M260C. It is the document to use when collecting current HTTP-started live dialogue evidence.

This is the operator-facing procedure for manually testing the Android-facing voice-control path with the CLI simulator.

The CLI simulator is an Android stand-in only. It sends HTTP commands and displays status. It does not capture, upload, process, or play audio. When dialogue mode is started, the backend opens the configured M260C microphone and plays assistant audio through the configured USB/external speaker.

## What Is Ready

- HTTP service entry: `voice_agent_ws/scripts/run_voice_control_service.sh`
- CLI Android simulator: `voice_agent_ws/scripts/run_voice_control_client.sh`
- Dialogue HTTP evidence checker: `voice_agent_ws/scripts/generate_dialogue_http_acceptance_report.sh`
- Goal audit checker: `voice_agent_ws/scripts/generate_goal_audit_report.sh`

Already verified:

- API contract acceptance: `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- Dry-run HTTP service acceptance: `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- CLI simulator acceptance: `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`
- All-scene non-dry-run guide playback: `voice_agent_ws/reports/guide_playback_acceptance/20260801_052051_705913/report.md`
- Unit tests: latest known result `Ran 115 tests ... OK`

Still required:

- Current HTTP-started live dialogue evidence with the M260C microphone.
- Short guide/dialogue/stop recovery soak through the same HTTP interface.

## Terminal 1: Start Backend Service

Run this in WSL:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765
```

Leave this terminal open. This is non-dry-run mode. It may play guide or assistant audio when commanded.

For local-only testing from WSL, `127.0.0.1` is enough. For Android on the same network, use the WSL/robot IP:

```text
http://<WSL_OR_ROBOT_IP>:8765
```

## Terminal 2: Start CLI Android Simulator

For local WSL testing:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_client.sh --base-url http://127.0.0.1:8765 --max-turns 2 --max-seconds 90 --audio-source alsa
```

Interactive keys:

- `1`, `2`, `3`: play the corresponding guide scene through `POST /guide/play`.
- `D`: toggle dialogue mode through `POST /voice/dialogue/toggle`.
- `G`: stop guide playback through `POST /guide/stop`.
- `X`: stop everything through `POST /voice/stop`.
- `L`: show recent control-service logs.
- `R`: refresh status.
- `Q`: exit the simulator.

For Android-style bounded dialogue, use `D`. After pressing `D`, speak into the M260C microphone during the active window.

Suggested two-turn script:

```text
第一轮：请简单介绍一下这里。
第二轮：停止。
```

Expected status behavior:

- Immediately after `D`: state becomes `dialogue_active`.
- After `max_turns=2`, `max_seconds=90`, or manual stop: state returns to `idle`.
- If guide playback is active, dialogue start returns `409 guide_playing` unless `--force` is used.

## Non-Interactive Commands

These are useful when you do not want the full interactive screen:

```bash
scripts/run_voice_control_client.sh --command health --base-url http://127.0.0.1:8765 --json
scripts/run_voice_control_client.sh --command scenes --base-url http://127.0.0.1:8765 --json
scripts/run_voice_control_client.sh --command status --base-url http://127.0.0.1:8765 --json
scripts/run_voice_control_client.sh --command toggle-dialogue --base-url http://127.0.0.1:8765 --max-turns 2 --max-seconds 90 --audio-source alsa --json
scripts/run_voice_control_client.sh --command stop-all --base-url http://127.0.0.1:8765 --json
```

For Android, the correct source is `alsa`, meaning backend-side M260C capture. Do not use Android-side audio capture. The existing `tcp` source is only a backend lab/debug option and is not part of the Android test path.

## Generate Evidence After The Dialogue Run

After the bounded dialogue has stopped and status is back to `idle`, generate the HTTP dialogue acceptance report:

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/generate_dialogue_http_acceptance_report.sh --min-turns 2
```

Expected pass criteria:

- Report status is `ok`.
- It finds a non-dry-run `dialogue_started` event in `logs/control_service/events.jsonl`.
- The session analysis has at least 2 turns.
- Qwen event turns are present.
- Error turns are 0.
- `assistant_spoken_text` is present for spoken replies.
- Markdown/JSON/XML/action markup is not spoken; structured text remains logged separately.

Then refresh the overall goal audit:

```bash
scripts/generate_goal_audit_report.sh
```

Expected audit change after a successful dialogue run:

- `dialogue_mode_through_http` should become `ok`.
- `hardware_capture_playback_probe` and `current_live_qwen_session` may be satisfied by equivalent current live dialogue evidence, depending on the resulting session quality.
- The old `real_robot_bridge_execution` gate remains separate from Android voice control unless a real robot bridge/API run is also performed.

## Emergency Stop

From the CLI:

```bash
scripts/run_voice_control_client.sh --command stop-all --base-url http://127.0.0.1:8765
```

Or press `X` in interactive mode.

If the backend terminal is still running and you need to stop the service itself, press `Ctrl-C` in Terminal 1.
