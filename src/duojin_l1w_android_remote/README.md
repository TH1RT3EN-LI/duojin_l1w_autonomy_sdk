# L1W Remote for Retroid Pocket 4

This APK targets the non-Pro Retroid Pocket 4 only: Android 11, `arm64-v8a`,
and the built-in `1334 x 750` display in forced landscape mode.

## Controls

- App launch opens a dedicated gateway setup screen. The main controls are shown only
  after the dog-side gateway accepts the configured address, port, and private token.
- Built-in left stick: forward/backward and lateral motion.
- Built-in right stick horizontal axis: yaw; its vertical axis is intentionally unused.
- Three compact bidirectional meters in the left control gutter show the normalized
  physical-stick throttle and exact commanded speed for forward/backward, lateral motion, and yaw;
  the high-level action entry sits directly below them.
- Collapsible high-level action drawer: stand, lie down, handshake, normal gait,
  low crawl and climb mode. All cards currently use the same offline render of
  the canonical L1W model in its standing pose as an explicit placeholder; it
  is neither an action-specific pose nor live pose feedback.
- The latched soft emergency stop remains permanently visible in the top bar.
- The top bar keeps the primary monocular/depth camera switch. When depth is
  active, a compact selector at the video surface's upper-left exposes D435 RGB,
  depth, infrared 1/2, and point-cloud visualization streams. Optional stream
  buttons only appear when a displayable stream URL is configured; the default dog-side
  RGB preview uses the robot's native 1920x1080 H.264 stream at
  `rtsp://192.168.234.1:8554/test`. A dedicated FFmpeg-backed QML item mirrors
  Dog Controller's RTSP/TCP, no-buffer, late-frame-drop receive path instead of
  relying on Android's Qt media backend. D435 RGB, colorized depth, infrared
  1/2, and the iron-red thermal preview use the same receiver through the NX
  on-demand RTSP gateway at `rtsp://192.168.234.234:8555/<path>`. The optional robot-side MJPEG gateway
  remains available at `http://192.168.234.1:46021/camera.mjpg` as a diagnostic
  fallback. The original D435 and thermal MJPEG endpoints remain internal
  diagnostic sources; they are no longer transmitted to the handheld.
- A third top-bar thermal button requests
  `rtsp://192.168.234.234:8555/thermal`. The NX opens, colorizes, and encodes
  the USB camera only while this route has an active viewer.
- The video surface is right-aligned at 16:9 with rounded corners, leaving a full-height
  control gutter on the left. Only the selected
  camera is requested, and only while the remote page has an authenticated gateway
  connection; switching pages, disconnecting, or changing cameras stops the old request.
- Mapping: live scan, bounded accumulated point map, robot pose and trajectory;
  start, save and stop are the only exposed workflow operations. Save success is
  shown only after the dog-side PCD, PGM, YAML and trajectory files are all on disk.
- Navigation: approved occupancy map, live scan, robot pose, planned path and a
  tapped goal; navigation has a separate deliberate safety unlock.
- Settings: gateway address/token, RK3588 RGB, D435 RGB/depth/infrared, and optional
  point-cloud visualization stream URLs.

There are no virtual joysticks. Android consumes the built-in controller's
joystick motion events before Qt can use them for focus navigation. The sticks
must be centered once when the remote page becomes active. Controller-input
heartbeat loss, switching away from the remote page, app suspension, session
replacement or TCP loss neutralizes motion. L1 + R1 + L2 + R2 toggles the ESP32
valve command once per complete press: `W`, then `S`, alternating after each
gateway acknowledgement. The first authenticated connection after app launch
automatically sends `W`. The home-page valve uses only its pipe and gate geometry:
horizontal means open (`W`) and vertical means closed (`S`). Other physical buttons are not assigned
to motion. Opening the action drawer also locks motion immediately; after it is
closed, the sticks must return to center before control is armed again.

The Android app never loads the vendor SDK. The gateway is the sole manual SDK
writer; navigation receives ownership only after the gateway has stopped,
latched e-stop and released its SDK instance.

## Action-pose asset

The packaged `1536 x 1024` action sheet is a `3 x 2` grid of `512 x 512`
tiles. For this placeholder release all six tiles are the same canonical L1W
standing render. Regenerate it with a PySide6 runtime that includes Qt Quick 3D
and an active X11/XWayland display:

```bash
python src/duojin_l1w_control_gui/tools/pose_renderer/render_pose_sheet.py \
    src/duojin_l1w_android_remote/qml/assets/action-poses/l1w-action-poses.png
```

## Android toolchain

The reproducible Docker build is the shortest path. It builds the exact Qt
6.8.0 Android ShaderTools and Multimedia modules, caches Gradle dependencies,
creates a persistent local development key, signs the release APK, and verifies
its signature:

```bash
./scripts/build_l1w_android_remote_docker.sh
```

The installable output is
`build/l1w-android-remote/L1W-Remote-Retroid-Pocket-4.apk`. Preserve
`build/l1w-android-signing` if devices must receive future APK updates without
uninstalling the previous version.

For an existing local Qt installation, install Qt 6.8 for
`android_arm64_v8a`, JDK 17, Android SDK platform 34, Android NDK
`26.1.10909125`, and matching Qt Multimedia/ShaderTools modules. Then run:

```bash
export QT_ANDROID_ROOT=/path/to/Qt/6.8.3/android_arm64_v8a
export QT_HOST_ROOT=/path/to/Qt/6.8.3/gcc_64
export ANDROID_SDK_ROOT=/path/to/Android/Sdk
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/26.1.10909125"
./scripts/build_l1w_android_remote.sh
```

Install the signed APK with `adb install -r <apk>`. On first launch, the connection
screen shows the current Wi-Fi SSID and enables **连接** only on the dog hotspot
`XG03-64T041`. Enter the dog-side gateway IP, TCP port `46000`, and the same private
token used by the gateway. Video URLs remain editable under **设置**.

The top bar shows the dog battery and Android hotspot RSSI. Mapping remains compatible with
manual physical-stick control. Navigation disables manual motion, loads the configured
approved map bundle and remains locked until the operator deliberately unlocks
its independent safety supervisor.
