# M260C Voice Agent Deployment

This repository keeps the new voice-agent implementation separate from the existing offline M260C SDK workspace.

## File Scope

- `api_key.example`: credential template. Copy to `api_key` locally or export equivalent environment variables.
- `.gitignore`: ignores `api_key`, runtime logs, WAV/PCM captures, SQLite indexes, caches, and local virtualenvs.
- `docs/index.html`: top-level documentation entry page.
- `docs/README.md`: current documentation orientation and maintenance rules.
- `docs/archived/legacy_intro/`: previous M260C documentation moved intact, with stylesheet links adjusted.
- `docs/architecture/voice_agent_plan.md`: first-version architecture, safety, logging, and test plan.
- `docs/architecture/current_status.md`: current product shape, deployment assumption, and remaining evidence gaps.
- `docs/architecture/engineering_spec.md`: current engineering objective, Git-history conclusions, readiness checks, and acceptance gates.
- `docs/architecture/completion_gates.md`: requirement-to-evidence matrix for deciding whether the goal is complete.
- `docs/operations/robot_industrial_pc_deployment_20260803.md`: WSL-to-industrial-PC deployment strategy, directory scope, SSH/rsync workflow, and acceptance order.
- `docs/operations/voice_agent_site_content_20260803.md`: guide audio, scene registry, and RAG content maintenance.
- `voice_agent_ws/config/`: model, audio, action, policy, and knowledge-index settings.
- `voice_agent_ws/config/action_bridge.example.json`: command bridge template for connecting confirmed handoff events to a real robot SDK/API wrapper.
- `voice_agent_ws/site_content/`: operator-maintained guide scene registry, guide WAV files, and Markdown knowledge base.
- `voice_agent_ws/scripts/`: installation, run, bridge, and index maintenance scripts.
- `voice_agent_ws/src/m260c_voice_agent/`: ROS2 Python package and offline-testable modules.

For current robot deployment from WSL, use the SSH/rsync wrapper. The first command is a dry-run; add `--apply` only after checking the file list.

```bash
voice_agent_ws/scripts/deploy_robot_sync.sh --target firefly@192.168.20.201 --dest ~/ros/m260c_robot_runtime
voice_agent_ws/scripts/deploy_robot_sync.sh --target firefly@192.168.20.201 --dest ~/ros/m260c_robot_runtime --apply
```

Use `--target jszr@192.168.20.202` for the alternate machine.

## Credentials

Preferred:

```bash
export DASHSCOPE_API_KEY="..."
export DASHSCOPE_REGION="cn-beijing"
```

Local-file fallback:

```bash
cp api_key.example api_key
$EDITOR api_key
```

The real `api_key` file is intentionally ignored by git.

## Ubuntu 22.04 / ROS2 Humble

```bash
voice_agent_ws/scripts/install_ubuntu22_ros2.sh
voice_agent_ws/scripts/rebuild_knowledge_index.sh
voice_agent_ws/scripts/validate_voice_agent_offline.sh
voice_agent_ws/scripts/generate_offline_acceptance_report.sh
voice_agent_ws/scripts/generate_handoff_acceptance_report.sh
voice_agent_ws/scripts/generate_vision_acceptance_report.sh
voice_agent_ws/scripts/generate_qwen_image_acceptance_report.sh
voice_agent_ws/scripts/generate_robot_bridge_acceptance_report.sh
voice_agent_ws/scripts/generate_goal_audit_report.sh
voice_agent_ws/scripts/analyze_voice_session.sh --session voice_agent_ws/logs/voice_agent/20260708_190248/session.jsonl --require-qwen --min-turns 2
voice_agent_ws/scripts/run_voice_agent.sh --doctor --doctor-skip-hardware
voice_agent_ws/scripts/run_voice_agent.sh --dry-run --text "停止"
```

When DashScope network access is available, run a current online Qwen WAV replay acceptance. This sends the selected WAV audio to DashScope/Qwen Realtime. Add `--image path/to/frame.jpg` to send a JPG/JPEG image in the same manual turn.

```bash
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh --wav path/to/input.wav --image path/to/frame.jpg
```

Use `voice_agent_ws/scripts/generate_goal_audit_report.sh` to decide whether the full engineering goal is complete. It aggregates the latest offline, handoff, vision, Qwen image, hardware, online Qwen, live-session, and real robot bridge reports.

For a ROS2 build:

```bash
cd voice_agent_ws
colcon build --symlink-install
source install/setup.bash
ros2 run m260c_voice_agent m260c_voice_agent --dry-run --text "停止"
```

## Audio Sources

- ALSA default for M260C: `hw:CARD=L6Microphone,DEV=0`.
- Offline WAV replay: `run_voice_agent.sh --dry-run --wav path/to/input.wav`.
- Local readiness check: `run_voice_agent.sh --doctor` after the microphone and speaker are attached, or `--doctor --doctor-skip-hardware` in a no-hardware shell.
- Hardware acceptance report: `voice_agent_ws/scripts/generate_hardware_acceptance_report.sh` captures a hardware snapshot, runs hardware doctor, records a short passive probe, and analyzes quality metrics without assuming speech is present. Use `--require-speech --duration 6` only for a controlled sample while someone is speaking into the M260C.
- Visual snapshot config: `voice_agent_ws/config/vision.json` defaults to disabled. Enable `static_file` or `command` capture to log snapshots when users ask visual questions such as `看一下`. `voice_agent_ws/scripts/generate_vision_acceptance_report.sh` verifies disabled-request logging, static snapshot copying, and runner `image_status` logging.
- Qwen Realtime image input: the WebSocket protocol uses `input_image_buffer.append` with a base64 JPG/JPEG payload in the same turn after at least one audio append. `voice_agent_ws/scripts/generate_qwen_image_acceptance_report.sh` verifies local event construction. A complete online proof still requires `generate_online_qwen_acceptance_report.sh --image path/to/frame.jpg` to return an `ok` report under real DashScope network/API access.
- Windows/WSL bridge: run `scripts/windows_mic_bridge.ps1` in Windows PowerShell and `scripts/wsl_pcm_tcp_receiver.py` or the agent TCP source in WSL.
- usbipd M260C attach: run `voice_agent_ws/scripts/m260c_usbipd_auto_attach.ps1` from Windows PowerShell. It selects `2207:0001 Digital_Array_Mic` as the microphone endpoint and `0d8c:0012 USB Audio Device` as the companion speaker/playback endpoint. Use `-NoSpeaker` only for capture-only diagnosis.
- Windows one-click attach: run `voice_agent_ws/scripts/m260c_windows_admin_attach.cmd` from Windows after plugging in the devices. It self-elevates through UAC, force-binds newly inserted endpoints when needed, releases Windows Audio for the speaker endpoint, and verifies WSL audio state.
- WSL usbipd and ALSA setup: run `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate` from WSL. It calls the PowerShell attach script, asks Windows UAC only when bind or Windows Audio release is needed, waits for both `arecord -l` and `aplay -l`, detects the correct capture/playback devices, updates `config/audio.json`, records a probe WAV, and plays a short probe tone.

For full voice interaction and echo-cancellation validation, `arecord -l` must show the M260C/XFM-DP microphone and `aplay -l` must show the USB speaker/playback card. A capture-only setup is useful for diagnosis but is not the complete robot voice loop.

If `usbipd attach` for the `0d8c:0012` speaker fails with `Device busy`, run the WSL helper with `--elevate --release-windows-audio`, or run the PowerShell attach script with `-ElevateIfNeeded -ReleaseWindowsAudio`. It temporarily stops the Windows Audio service while handing the USB speaker to WSL, then starts the service again. Avoid `--force-reset-usb` unless usbipd says endpoints are attached but WSL cannot recover them.

The live ALSA path uses a background capture buffer so Qwen network latency and reply playback do not block `arecord` reads. If Qwen rejects a turn, the agent saves the WAV and JSONL record, reconnects the realtime session, and continues listening. Use `run_voice_agent.sh --qwen-wav path/to/turn.wav` to replay an exact captured turn through Qwen without reopening the microphone.

After any live or Qwen WAV run, generate a session evidence report with `voice_agent_ws/scripts/analyze_voice_session.sh --require-qwen --min-turns 2`. The report is written under `voice_agent_ws/reports/session_analysis/` and checks turn count, transcripts, assistant text, Qwen event traces, audio metrics, action results, image status, and logged errors. For Qwen WAV replay, `voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh` runs the replay and session analysis as one report under `voice_agent_ws/reports/online_acceptance/`.

### USB/IP Troubleshooting Notes

`usbipd list` states matter:

- `Shared` means Windows allows sharing but the device is not yet in WSL.
- `Shared (forced)` means force-bind has happened, but Windows may still be using the device.
- `Attached` means the device has been handed to WSL; only then should `arecord -l` or `aplay -l` show ALSA devices.

If the first helper run only changes devices from `Shared` to `Attached` and exits after `Attach complete`, run the helper again. The second run should enter the WSL-side probe phase, update `audio.json`, record a short WAV, and play a tone.

2026-08-03 current WSL hardware attach note: after the microphone and companion USB speaker were plugged into the Windows host, `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate` attached bus `3-1` (`2207:0001`, `Digital_Array_Mic`) and bus `2-2` (`0d8c:0012`, `USB Audio Device`) through usbipd. The second run detected capture `hw:CARD=XFMDPV0018,DEV=0`, playback `plughw:CARD=Device,DEV=0`, updated `voice_agent_ws/config/audio.json`, recorded `/tmp/m260c_wsl_probe.wav`, and played `/tmp/m260c_playback_probe.wav`.

## Site Content

Operator-editable guide and RAG content is centralized under `voice_agent_ws/site_content/`:

- `site_content/guide_scenes.json`: scene IDs, titles, spoken text, WAV paths, duration hints, and tags.
- `site_content/guide_audio/`: local guide narration WAV files played by `/guide/play`.
- `site_content/knowledge/`: Markdown files indexed for Qwen Omni Realtime dialogue RAG.

The HTTP control service defaults to `site_content/guide_scenes.json` and falls back to the older `config/guide_scenes.json` only for compatibility. `config/knowledge.json` points the RAG index at `site_content/knowledge`.

`-Verify` is a PowerShell script parameter. It must be included in the same command as `-File .\scripts\m260c_usbipd_auto_attach.ps1`; entering `-Verify` alone at the PowerShell prompt is interpreted as a missing command.

Codex can call Windows PowerShell from WSL for ordinary commands, but it cannot create an administrator PowerShell token by itself. Any `bind --force`, Windows Audio service release, or UAC elevation must be confirmed by the user through the generated admin script or elevated PowerShell.

Do not use `--force-reset-usb` as the first recovery step. In the 2026-07-09 session it was observed to make recovery worse in some states. Prefer checking power, cable, hub, Windows Audio ownership, and `usbipd` state first.

## Safety Boundary

The first implementation defaults to a mock dog adapter. `config/actions.json` can also use `jsonl_handoff` to append confirmed actions to `logs/action_handoff/actions.jsonl` for an external bridge. Inspect pending events with `python3 -m m260c_voice_agent.action_handoff --workspace voice_agent_ws`; use `--consume --ack-simulated` to advance the local cursor and write simulated results during integration tests. `voice_agent_ws/scripts/generate_handoff_acceptance_report.sh` exercises the full local bridge contract: direct `stop`, confirmed movement, JSONL consumption, cursor advancement, and simulated ack. `voice_agent_ws/scripts/generate_robot_bridge_acceptance_report.sh` validates real bridge evidence and rejects simulated ack as completion evidence; bridge result rows must include a successful status, non-empty `bridge_id`, timestamp, matching handoff line, and matching action. Real robot integration should replace only the adapter/bridge layer after the real action API is known. Keep the local FSM and action whitelist in front of any physical actuator.

For an external SDK or HTTP/ROS wrapper, use `voice_agent_ws/scripts/run_action_bridge.sh --config config/action_bridge.local.json`. The config maps each whitelisted action to an argv array; no shell is used, and the handoff event JSON is passed on stdin. The command bridge writes `logs/action_handoff/results.jsonl`, which can then be checked by `generate_robot_bridge_acceptance_report.sh`. A local test command is useful for integration, but it is not final completion evidence unless it calls the real robot API or physical bridge.

Visual capture is currently a local snapshot/logging boundary. If `vision.json` is disabled, visual requests are logged but no image is claimed. If enabled, snapshots are saved into the session directory for inspection and optional Qwen replay. The local boundary is covered by the vision acceptance report; the Qwen image event contract is covered by the Qwen image acceptance report. Do not claim complete visual understanding until an online Qwen run with a real image produces an `ok` report.
