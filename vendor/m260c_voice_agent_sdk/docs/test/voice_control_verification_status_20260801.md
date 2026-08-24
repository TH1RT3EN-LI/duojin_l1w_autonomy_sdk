# M260C Voice Control Verification Status (2026-08-01)

## 摘要

This snapshot records the Android-facing voice-control state after the late-night no-audio verification pass. It distinguishes dry-run control evidence, real guide playback evidence, and the live dialogue evidence still required before declaring the goal complete.

This snapshot records the current Android-facing voice-control state after the late-night no-audio verification pass.

Architecture boundary: Android is only the remote-control/status surface. It must not process, stream, record, or play audio. Audio capture/playback remains on WSL/the robot industrial PC through the configured M260C microphone and USB speaker.

## Passed Without Audio

- Full unit suite passed:
  - Command: `PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests`
  - Latest known result after Web remote coverage: `Ran 115 tests ... OK`
- Machine-readable HTTP API contract passed:
  - `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- Embedded dry-run HTTP control service acceptance passed:
  - `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- Embedded dry-run CLI Android simulator acceptance passed:
  - `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`
- Latest goal audit correctly remains incomplete instead of overclaiming:
  - `voice_agent_ws/reports/goal_audit/20260801_052112/report.md`

## Passed With Real Hardware Evidence

- WSL can see the M260C microphone and USB speaker after the existing prepare flow.
- USB speaker ALSA `PCM` volume was lowered to 30% for late-night work.
- A passive 3 second capture probe completed without requiring speech. Its silence-level result is not a hardware failure:
  - `voice_agent_ws/reports/hardware_acceptance/20260801_045352/report.md`
- The `entrance` guide scene was triggered through the Android-equivalent HTTP path and finished with `returncode=0`:
  - `voice_agent_ws/reports/guide_playback_acceptance/20260801_050151_710062/report.md`
- All configured guide scenes were then verified through the non-dry-run HTTP path:
  - `voice_agent_ws/reports/guide_playback_acceptance/20260801_052051_705913/report.md`
  - `entrance=ok`, `main_exhibit=ok`, `closing=ok`, all with `returncode=0`.
- Dialogue playback code now keeps spoken text and structured text separate. Markdown/JSON/XML/action markup in the spoken transcript suppresses playback, and audio without a clean spoken transcript is suppressed when structured markup is present.

## Still Required Before Declaring The Goal Complete

- Start live dialogue through the HTTP control surface, speak controlled turns into the M260C, analyze the resulting session, and generate a `dialogue_http_acceptance` report with status `ok`.
- Run a short guide/dialogue/stop soak through the same HTTP interface and record the recovery evidence.
- Preserve the known non-Android-system boundary: the old real robot bridge execution gate remains `fail` until a real bridge/API consumes handoff events and reports execution.

## Current Audit Summary

Latest audit:

- `voice_agent_ws/reports/goal_audit/20260801_052112/report.md`

Status counts:

- `ok=9`
- `warn=2`
- `incomplete=0`
- `fail=1`
- `missing=1`
- `required=13`

Blocking gates:

- `dialogue_mode_through_http=missing`: no current HTTP-started live dialogue session with ok analysis.
- `hardware_capture_playback_probe=warn`: link is ok, but controlled speech quality remains unverified.
- `current_live_qwen_session=warn`: prior live session exists, but it is not current and contains one error turn.
- `real_robot_bridge_execution=fail`: no real bridge result rows prove physical or API-level robot execution.
