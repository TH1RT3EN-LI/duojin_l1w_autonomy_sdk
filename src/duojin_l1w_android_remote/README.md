# L1W Remote for Retroid Pocket 4

**0.9.7（155）** 的机械臂动作页按顺序显示「归零」「拿」「wp」。保存的姿态名为 `wp` 时，掌机使用狗端提供的动作 ID 执行。狗端未提供的动作显示为灰色。顶部 Wi-Fi 图标跟随掌机的实际无线链路；已连接但系统未提供信号强度时，图标显示小勾。

自 **0.9.3（versionCode 151）** 起，连接配套机器人服务后，可在机械臂的“动作”页输入名称并点“保存当前姿态”。机器人保存点击时的六轴实测角度，重启后仍可调用。

掌机应用支持在前台自动连接机器狗热点。机械臂与遥控页在作业期间复用，离开页面时停止该页视频，解码资源在后台释放。

0.8.0 起保留首页等非遥控页面的真实回中采样；仅在有效回中记录存在时允许进入遥控后直接操作。输入失效、失焦、丢弃可能变化的排队采样或控制连接中断后，重新建立回中记录。该版本还包含此前的持续推杆、面板切换和动作等待体验修复。

See [architecture and maintenance boundaries](ARCHITECTURE.md) for ownership,
safety invariants and offline verification scope.

This Qt 6 application targets the non-Pro Retroid Pocket 4 (Android 11,
`arm64-v8a`, landscape 1334 × 750). The handheld connects to the dog-side
remote gateway; the vendor SDK runs on the dog, not on Android.

## Connection

On DPilot 0.9.1 and later, open **设置 → 连接 → 热点设置** on the handheld to enable
automatic hotspot connection. Confirm the SSID (initially `XG03-64T041`), enter the WPA2
passphrase (leave it blank for an open hotspot), and select **保存并连接**. The Retroid's
Android 11 requires Wi-Fi and location to be turned on and DPilot to have precise location
permission. Approve the Android connection prompt on first use. DPilot keeps the settings
on the handheld and requests the hotspot while the app is in the foreground. Once the
access point has been identified, the app waits for it if the dog is still starting.
Android can remember approval for the same access point. To retry after cancelling the
prompt or to pair a replacement hotspot, use **保存并连接** again. **关闭自动连接** releases
the request and lets you continue using a manually selected network.

The selected network must be able to reach the gateway. The connection
page shows the current Wi-Fi and accepts separate gateway and D435 video hosts, a TCP
port (default `46000`) and control token. The previous values are retained in Android's
app-private settings. The app automatically connects using those values on startup and retries after disconnection. Open **设置 → 连接** to edit; saving reconnects automatically. If **开始** is pressed while disconnected, the app waits briefly for the connection before opening connection settings. The app does not require a specific Wi-Fi SSID. For the original
hotspot the gateway defaults to `192.168.234.234`.

The D435 RTSP URLs use the configured video host and port `8555`. Existing
settings initially use the previously configured gateway host for video; the
two hosts can then be changed independently. The monocular feed is relayed
without re-encoding at `rtsp://<gateway>:8555/mono`;
the original `rtsp://192.168.234.1:8554/test` remains the software fallback.
The Android player uses Media3 RTSP and the platform H.264 decoder, with
FFmpeg as a fallback. Thermal video is disabled. See
[video diagnosis and deployment](../../docs/L1W视频延迟诊断与部署_20261113.md).
The optional **机械臂服务器** setting accepts a host name or IP address; leaving it blank
uses the video server address. The handover preview and read-only status use port 8765.
These connections are separate from the control gateway and require the Handover service
to be reachable from the handheld on the trusted network.
The token is retained in app-private settings, not encrypted by this application.
The gateway protocol uses a token over unencrypted TCP; use a trusted network.

An authenticated replacement session takes control only after its hello has
been validated. Motion is stopped on loss of input, telemetry or connection;
a new session is not automatically stopped unless an explicit or SDK stop remains latched. The client attempts reconnects
after a connection or telemetry timeout.

## Pilot UI 0.6.13

The Pilot 2 inspired interface uses a shared header, operation toolbar, telemetry
footer and 460 px side panel on a 1334 × 750 design canvas. `PilotSession.qml`
owns page/mode, local motion arming and pending unlock state. `PilotApp.qml`
loads management or operation views. The existing C++ gateway, gamepad, map and
video backends remain in use. Old QML pages stay on disk for reference but are
not included in the executable's QML module.

Implemented views: home, remote, mapping, navigation, health, local map library,
connection, control guide, display, about, actions, speed limits,
camera selection, alerts, save result and motion lock state. They share
`RemoteTheme.qml`, `PilotButton.qml`, `PilotText.qml` and related primitives.

Inline explanatory footnotes have been removed from operational and management
views; labels, live status, errors and structured control mappings remain.
The control guide shows non-interactive illustrations of the on-screen stop and
unlock buttons alongside their locations and operating instructions.
Its solid, beveled direction SVGs share the physical thumbstick's gray palette;
straight arrows indicate translation and mirrored curved arrows indicate turning.
Home provides one operation entry (or connection setup when disconnected); remote,
mapping and navigation mode selection remains in the shared operation header.
Operations open directly. The local remote-control lock defaults to off; an
active manual-control context and a fresh centered gamepad sample are required
before joystick commands are sent. The remote view explains unmet conditions.
Management navigation uses a shared 26 px SVG icon column and a fixed text start,
with consistent 24-unit geometry, 1.8-unit rounded strokes and day/night colors.
Offline QML fixtures are stored as `.qml.in` and copied into the host build only,
so Android's recursive deployment scan cannot package their QtTest imports.
The header battery indicator uses `PilotBattery.qml`: fill follows real
telemetry with a 180 ms transition (disabled by reduced motion), amber at 20%
or below and red at 10% or below. Missing/disconnected data uses an unknown
outline instead of displaying an empty battery; percentages remain readable.
The home device illustration uses the user-provided wheeled robot cutout in
`qml/assets/branding/l1w-home-robot.png`, with genuine alpha and no opaque image
backplate so it blends into both day and night themes.
The shared header combines gateway connection and control/telemetry health into
one status: disconnected, connected and healthy, or connected with a control
fault. Tap it for details. Video readiness is shown inside the video view.

Display settings persist night/day appearance, reduced motion and video
information overlay. Typography uses fixed shared tokens (20 px body, 16 px
labels); the obsolete font-size preference is removed on application startup.
Three speed limits persist independently. Panel
opening/closing takes 220/160 ms; button color feedback takes 80 ms. Reduced
motion disables these decorative transitions. Hold actions show progress and
require 850 ms; cancellation/reentry cannot produce a second action in one press.

The video/map swap retains one video component and works in all three operation
modes without changing the task. Camera choices and view captions share clear
Chinese names for monocular, color, depth, infrared 1/2 and point-cloud streams.
Video has no decorative outer border. A 24 px SVG in a 48 px touch target swaps
the inset and main views; only the main map accepts navigation goal taps.
Buttons with SVGs center icon and text together, including stop and day/night
appearance. The control guide uses realistic thumbstick illustrations with
direction arrows; these remain read-only diagrams for the physical gamepad.
Battery labels reserve measured width for `100%`, and full charge fills the
entire interior of the battery outline.
There is no fabricated thermal stream, recording feature or sample map in the
production app. Empty/offline states remain visible until real data arrives.

The map library stores at most 64 local records with bounded point-cloud
previews. A record is created only after a matching successful bridge save ACK;
transport ACKs, rejected/stale/duplicate ACKs do not create entries. The preview
is captured when save is requested so workflow shutdown cannot erase it before
confirmation. If the local record file is unreadable, malformed or exceeds its
size limit, it is preserved and writes are refused with an error instead of
silently replacing it. Rename/remove affect the handheld record only. Navigation uses
the gateway's current approved map: selecting a library record does not activate
or delete a remote map because that API is not exposed by the gateway.

## Mechanical-arm mode

The operation header includes **机械臂** alongside remote, mapping and navigation.
It displays the Handover MJPEG preview and read-only vision, stitch, hand and gripper
status; target and fresh measured gripper openings are shown separately. Stale and
unavailable values are not presented as live. The preview is disconnected while the
mode is not visible or the app is backgrounded. Entering the mode leaves manual chassis
control, and returning to remote mode requires a new neutral gamepad sample.

The **启动** and **关闭** device-function controls are placeholders and are disabled.
This integration does not send arm or gripper commands. The header **停止** button is
temporarily disabled in arm mode and is not an arm emergency stop; in remote mode it retains the chassis stop behavior. The Handover endpoint
is unauthenticated HTTP on the trusted LAN, and its exact deployed version and actual
video and status latency must be validated on the robot and handheld.

## Controls and scope

- Left stick: forward/backward and lateral motion; right stick horizontal: yaw.
- The local lock button stops joystick output and blocks gamepad navigation
  and posture actions until the operator releases it. This local lock does not
  clear the gateway STOP latch or cancel an autonomous navigation task.
- On the first entry into remote mode, the first fresh gamepad sample enables
  joystick motion without requiring a prior centering gesture if the sticks
  were centered on entry. Joystick input on the home page never commands motion;
  a stick held while entering remote mode must first be centered. Camera, speed
  and alert panels keep joystick control active. The action panel pauses motion;
  an already centered stick stays ready when it closes. Moving a stick during
  that pause requires centering it before driving again. Only the three mapped
  motion axes participate in centering; the unused right vertical axis does not.
- Android joystick events report changes, not a periodic heartbeat. A held axis
  remains valid until release or input invalidation. Focus loss, device removal,
  page/mode changes and connection loss stop motion; returning after a control
  boundary requires a fresh centered sample. Gateway motion leases still expire
  if the command connection stops refreshing them.
- The top bar keeps **阻尼停止** in a fixed location; the left toolbar opens camera,
  map library, actions and speed panels.
- Gateway STOP is separate from the local lock. It is released by the explicit
  single-click release only after a matching gateway acknowledgement and a later current
  status report; older gateways must be updated to support that confirmation.
  A late status report alone cannot release the local STOP latch.
  Release needs an active gateway channel, not a connected gamepad, a closed panel
  or centered input. It neither stands the robot nor replays a held joystick.
- Posture requests suppress repeats while awaiting their matching SDK result,
  without an additional 2.5-second cooldown. After 8 seconds without a result,
  the UI reports an unknown result and allows an explicit retry. It never retries
  automatically; the gateway's existing queued/in-flight action gate rejects
  competing commands while the SDK call is still running. A late matching result
  can resolve the unknown result, but cannot finish a newer request. SDK acceptance
  is not a claim that the physical posture is complete.
- Navigation is shown when the gateway advertises it. Fresh geometry, a map and
  workflow connection are required before unlocking/confirming a goal.
- Page/mode/panel transitions and app focus loss request navigation safety lock.
  Background/disconnect also queues that request before closing the transport.
  This is a control request, not proof of physical stopping after a broken
  link; robot-side watchdog behavior remains a separate integration boundary.
- Valve control is disabled: there is no valve control in the app, no automatic
  valve command on connection, and the gateway rejects valve commands, including
  those sent by older clients. The separate valve relay service is not started
  by the gateway. Existing installations must disable that service separately.

## Build

From the repository root:

```bash
./scripts/build_l1w_android_remote_docker.sh
```

The normal signed output is
`build/l1w-android-remote/L1W-Remote-Retroid-Pocket-4.apk`. Preserve the
existing `build/l1w-android-signing` directory to keep the same signing identity
for updates. For local Android builds see `scripts/build_l1w_android_remote.sh`.
Do not expose the gateway TCP port directly to the internet.

The historical deployment guide may describe older features; this README and
the code describe the current connection and valve behavior.

## Offline validation

### Robot lock integration contract

The handheld only offers the robot lock action if the gateway advertises both
`robot_lock_state_v1` in `protocol_extensions` and `lock` in
`high_level_actions`. With this extension, every telemetry frame must carry a
positive, increasing `seq` and `robot_lock_state` equal to `locked`, `unlocked`,
or `unknown`, derived from current robot-side feedback. Missing or invalid
state is unknown. A lock request inhibits joystick movement until fresh lock
confirmation or a correlated rejection; a successful dispatch alone does not
confirm the physical state. When locked, joystick motion remains disabled but
other advertised posture actions stay available. A fresh centered stick is
required before driving resumes.

This is a handheld-side contract for future gateway integration. The current
gateway does not advertise it or implement the official lock action; this
change alone does not enable locking on the robot.

Host Qt 6.8 needs Core, Gui, Network, Quick, QuickControls2, Multimedia, QuickTest
and Test. Configure a separate host build with `-DPILOT_UI_TESTS=ON`; Android
explicitly rejects this option. It compiles the actual production QML into a
Quick Test runner using fake input/data providers. `pilot_controller_tests`
uses a localhost TCP gateway to test real `RemoteController` save ACK handling,
preview retention, background/disconnect navigation lock and connected teardown.
No robot or camera is contacted by these tests.

From the repository root after the host build:

```bash
src/duojin_l1w_android_remote/tests/run-offline.sh build/pilot-ui-tests
```

The script isolates settings/data in a temporary directory and writes screenshots
under `build/pilot-ui-tests/screens`. Rendering checks include all 17 views plus
day-theme and battery-state variants. Host render tests do not verify Android Media3 decoding,
physical gamepad delivery, touch latency, or real robot motion.

## Battery-box floating panel

The floating lightning button in the arm operation view opens a draggable panel with live bus voltage,
shunt voltage, estimated current and power. The panel shows
unavailable rather than stale values on sensor or gateway timeout. An A1Z side
silhouette in the header shows the measured box voltage when available. The box
icon and voltage are green for a fresh D7 high level and gray for low or unknown.
D7 is an unverified input and does not establish that the arm is actually powered.
The battery panel's power-control button is disabled: the currently installed
diagnostic firmware only reads D7 and provides no switch-control protocol.
The box does not supply state of charge; the icon is not filled as a percentage. The
pack is rated 25.9 V and 6000 mAh, with a 29.4 V full-charge voltage and a
24 V arm supply target; its cutoff and the sensor wiring location have
not been confirmed, so no state-of-charge percentage is calculated. The
existing robot SDK battery percentage remains separate. Set up the optional robot-side
USB reader as described in the gateway README; the feature is unavailable with
older gateways or without compatible diagnostic firmware and wiring.

## Temporary mapping and navigation availability

Mapping and navigation entry points display a transient, noninteractive
“暂未开启” message and do not enter those workflows. The gateway rejects their
start requests by default, including requests from older clients; stop and safety
lock actions remain available. This source change does not modify or stop services
already running on a robot.

The arm page includes video, action and gripper drawers and the battery-box
panel. The current Handover service exposes a shared video view and does not
accept remote model switching or remote gripper control, so those options are
disabled instead of simulating successful operations. The local “不显示” video
choice stops this client's preview without changing the service.
