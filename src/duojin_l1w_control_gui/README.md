# L1W Console

Qt 6 / Qt Quick desktop console for the DuoJin L1W. The application contains a
real Genisom L1W SDK backend. Telemetry and camera output remain empty until a
robot connection is active.

## Build

On the current development machine, the Qt 6 dependencies are installed under
`~/.local/opt/qt6-l1w`. Build and start with:

```bash
./scripts/build_l1w_console.sh
./scripts/start_l1w_console.sh
```

The start script builds the application automatically when the executable does
not exist.

### System-wide Qt installation

Install Qt 6 development packages on Ubuntu:

```bash
sudo apt install build-essential cmake \
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev \
  qml6-module-qtquick-controls qml6-module-qtmultimedia
```

Configure and build from the repository root:

```bash
cmake -S src/duojin_l1w_control_gui -B build/l1w-console \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/l1w-console -j
./build/l1w-console/duojin_l1w_console
```

The build selects the bundled `x86_64` or `aarch64` L1W SDK automatically and
copies its shared library beside the executable.

## Robot and camera

- Open **设置**, set the local IP, robot IP and UDP port, then connect.
- The robot must send its SDK state stream back to the same local IP and port.
- **相机** opens the robot's onboard RTSP stream directly at
  `rtsp://<robot-ip>:8554/test`; local camera devices are never accessed.
- **信号** is the signal quality of the control computer's active Linux Wi-Fi
  interface, read from `/proc/net/wireless`.

Motion commands are repeated while a direction is held and a zero-velocity
command is sent on release, disconnect and normal application shutdown. This is
only the intentionally small first safety layer; a process-independent watchdog
is not included yet.

Third-party artwork and component notices are listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).
