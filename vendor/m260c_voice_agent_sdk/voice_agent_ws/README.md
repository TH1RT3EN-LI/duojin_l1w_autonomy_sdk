# M260C Voice Agent Workspace

This is a standalone ROS2/Python workspace for the first M260C voice-agent implementation.

Quick local checks without hardware:

```bash
scripts/validate_voice_agent_offline.sh
scripts/generate_offline_acceptance_report.sh
scripts/generate_handoff_acceptance_report.sh
scripts/generate_vision_acceptance_report.sh
scripts/generate_qwen_image_acceptance_report.sh
scripts/generate_control_api_contract_acceptance_report.sh
scripts/generate_control_service_acceptance_report.sh --embedded-http
scripts/generate_control_client_acceptance_report.sh
scripts/generate_guide_playback_acceptance_report.sh --required-scene entrance
scripts/generate_dialogue_http_acceptance_report.sh
scripts/generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60
scripts/generate_robot_bridge_acceptance_report.sh
scripts/generate_goal_audit_report.sh
scripts/analyze_voice_session.sh --session logs/voice_agent/20260708_190248/session.jsonl --require-qwen --min-turns 2
scripts/rebuild_knowledge_index.sh
scripts/run_voice_agent.sh --doctor --doctor-skip-hardware
scripts/run_voice_agent.sh --dry-run --text "停止"
scripts/run_voice_control_service.sh --help
scripts/run_voice_control_client.sh --help
scripts/deploy_robot_sync.sh --help
python3 -m unittest discover -s src/m260c_voice_agent/tests
```

Attach the M260C microphone endpoint from Windows PowerShell:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\m260c_usbipd_auto_attach.ps1 -ElevateIfNeeded -Verify
```

For a Windows-side one-click path after plugging in the devices, run:

```cmd
scripts\m260c_windows_admin_attach.cmd
```

Or prepare the full WSL audio side from WSL. This attaches both the M260C microphone endpoint and the companion USB speaker endpoint, then updates `config/audio.json`.

```bash
scripts/m260c_wsl_audio_prepare.sh --elevate
scripts/run_voice_agent.sh --doctor
scripts/generate_hardware_acceptance_report.sh
scripts/generate_hardware_acceptance_report.sh --require-speech --duration 6
```

The default hardware acceptance probe validates the capture/playback path and records quality metrics; it does not assume someone is speaking. Use `--require-speech` only for a controlled sample while speaking into the M260C.

Run controlled audio-quality experiments:

```bash
scripts/apply_audio_profile.py --list
scripts/apply_audio_profile.py baseline_lab
scripts/m260c_record_baseline_calibration.sh --site same_room
scripts/compare_audio_baselines.py
scripts/m260c_record_experiment_matrix.sh --phase baseline
scripts/m260c_record_experiment_matrix.sh --phase baseline --no-enter
scripts/summarize_audio_experiments.py recordings/experiments/RUN_ID
```

Action execution stays behind the local FSM. `config/actions.json` defaults to the `mock` adapter. For an external robot bridge, run the agent with `--actions-config actions.handoff.example.json`; confirmed actions will be appended to `logs/action_handoff/actions.jsonl` without editing the safe default config.

Inspect pending handoff events and run a real command bridge:

```bash
scripts/run_voice_agent.sh --actions-config actions.handoff.example.json --text "停止"
python3 -m m260c_voice_agent.action_handoff --workspace .
scripts/run_action_bridge.sh --config config/action_bridge.local.json --limit 1
scripts/generate_handoff_acceptance_report.sh
scripts/generate_robot_bridge_acceptance_report.sh --required-action stop
```

`scripts/run_action_bridge.sh` consumes confirmed JSONL handoff events with a no-shell command bridge. Each action maps to an argv array in a JSON config, and the handoff event is passed to the command on stdin. Start from `config/action_bridge.example.json`, replace every command with the real robot SDK/API wrapper, then run `scripts/generate_robot_bridge_acceptance_report.sh` against the resulting `logs/action_handoff/results.jsonl`. A successful wrapper must print one JSON object on stdout with `mode` set to `real_robot_api`, `physical_robot`, `robot_sdk`, `robot_ros2`, or `hardware_api`, plus a receipt such as `receipt_id`, `robot_timestamp`, `api_response`, `robot_state_after`, or `hardware_observation`. Local simulated acks, dry runs, mock modes, or commands that only return 0 are not accepted as completion evidence.

Visual requests are detected locally from phrases such as `看一下` or `拍一张`. `config/vision.json` defaults to disabled; set `enabled=true` with `source=static_file` or `source=command` to copy or capture a snapshot into the session log directory when a visual request is detected. Run `scripts/generate_vision_acceptance_report.sh` to verify disabled-request logging, static snapshot copying, and runner `image_status` logging. Run `scripts/generate_qwen_image_acceptance_report.sh` to verify the local Qwen Realtime WebSocket image event contract; this is an offline protocol check, not proof of online image understanding.

Analyze a live or historical `session.jsonl` after Qwen runs:

```bash
scripts/generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60 --min-turns 2
scripts/analyze_voice_session.sh --session logs/voice_agent/20260708_190248/session.jsonl --require-qwen --min-turns 2
scripts/analyze_voice_session.sh --require-qwen --min-turns 2
```

`generate_live_qwen_acceptance_report.sh` starts the live ALSA/TCP agent with bounded stop conditions, prints and records the exact `session.jsonl`, then runs `--require-qwen` analysis. Use it for current microphone evidence; it requires someone to speak the requested turns into the M260C during the run.

Run an online Qwen WAV replay acceptance when API/network access is available. This sends the selected WAV audio to DashScope/Qwen Realtime.

```bash
scripts/generate_online_qwen_acceptance_report.sh
scripts/generate_online_qwen_acceptance_report.sh --wav path/to/input.wav
scripts/generate_online_qwen_acceptance_report.sh --wav path/to/input.wav --image path/to/frame.jpg
```

Generate the current completion audit:

```bash
scripts/generate_goal_audit_report.sh
```

Run the WSL/robot-side control service for the Android remote-control prototype:

```bash
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
curl http://WSL_OR_ROBOT_IP:8765/health
curl http://WSL_OR_ROBOT_IP:8765/guide/scenes
```

The service exposes `GET /health`, `GET /voice/status`, `GET /guide/scenes`, `POST /guide/play`, `POST /guide/stop`, `POST /voice/dialogue/start`, `POST /voice/dialogue/stop`, `POST /voice/dialogue/toggle`, `POST /voice/stop`, and `GET /logs/latest`. Android should treat it as the only voice-module control surface. Guide playback and dialogue mode are mutually exclusive by default; pass `force=true` only for an explicit user override. Every response includes `request_id` and `response_timestamp`, and every error includes a top-level `error_code`.

Android is only a control/status client. It should not capture, upload, process, or play audio. Guide playback, M260C microphone capture, Qwen Realtime audio, speaker playback, VAD, action safety, and logs remain on the WSL/robot-side service.

Operator-maintained guide and RAG content is centralized under `site_content/`:

- `site_content/guide_scenes.json`: guide scene IDs, titles, spoken text, local WAV paths, duration hints, and tags.
- `site_content/guide_audio/`: local guide narration WAV files on WSL/the robot industrial PC.
- `site_content/knowledge/`: Markdown files used by `scripts/rebuild_knowledge_index.sh` for local RAG.

Engineering configuration remains under `config/`, including `audio.json`, `model.json`, `knowledge.json`, `actions.json`, `policies.md`, and `vision.json`.

Generate or refresh Windows SAPI test guide narration:

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\generate_guide_audio_sapi.ps1 -Workspace . -VoiceName "Microsoft Huihui Desktop" -Overwrite
```

Run the command-line Android entry simulator:

```bash
scripts/run_voice_control_client.sh --base-url http://127.0.0.1:8765
scripts/run_voice_control_client.sh --command play --scene-id entrance
scripts/run_voice_control_client.sh --command toggle-dialogue --max-turns 2 --max-seconds 60
scripts/run_voice_control_client.sh --command stop-all
```

The simulator maps scene keys to `POST /guide/play`, `D` to `POST /voice/dialogue/toggle`, `G` to `POST /guide/stop`, `X` to `POST /voice/stop`, `L` to `GET /logs/latest`, and its status bar comes from `GET /voice/status`.

Android/control-interface test records live under `../docs/test/`, especially `voice_control_http_api_20260801.md` and `voice_control_full_flow_plan_20260801.md`.

Deploy from the WSL development copy to the robot industrial PC:

```bash
scripts/deploy_robot_sync.sh --target firefly@192.168.20.201 --dest ~/ros/m260c_robot_runtime
scripts/deploy_robot_sync.sh --target firefly@192.168.20.201 --dest ~/ros/m260c_robot_runtime --apply
```

The deployable scenic/RAG assets live under `site_content/`. Runtime logs, reports, recordings, local credentials, generated build trees, Android SDKs, and vendor source archives are intentionally excluded from the sync. See `../docs/operations/robot_industrial_pc_deployment_20260803.md`.

Build as a ROS2 package:

```bash
colcon build --symlink-install
source install/setup.bash
ros2 run m260c_voice_agent m260c_voice_agent --dry-run --text "停止"
```
