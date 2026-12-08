# L1W Remote Gateway

The gateway is the only process allowed to call the Genisom L1W SDK. Remote
clients submit replaceable velocity targets; the gateway publishes them to the
SDK at 20 Hz and drops them after a maximum 500 ms lease. A disconnected client,
expired lease, new controller session, or latched soft emergency stop produces a
neutral command on the robot-side worker. A candidate connection must authenticate
before replacing the active session; incomplete handshakes time out after five
seconds. Valve commands are disabled and the gateway does not start a valve relay.

## Build

```bash
cmake -S src/duojin_l1w_remote_gateway -B build/l1w-remote-gateway \
  -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/l1w-remote-gateway
ctest --test-dir build/l1w-remote-gateway --output-on-failure
```

The host needs `nlohmann-json3-dev`, a C++17 compiler, CMake, and Ninja.

The default test build runs the C++ tests but does not include the Python-driven
socket integration test. To include it, install Python 3 and configure with
`-DDUOJIN_GATEWAY_SOCKET_TESTS=ON` before building and running CTest. Its test
gateway binds only to loopback and uses a fake SDK. Its result-correlation
case starts the fake robot runtime. CMake reports when this test is disabled.

For the socket-level session integration test, run the gateway binary and test
inside a network namespace or a container with `--network none`; the test starts
the SDK with loopback addresses and must not connect to a real robot:

```bash
DUOJIN_TEST_GATEWAY=/absolute/path/to/duojin_l1w_remote_gateway \
  python3 src/duojin_l1w_remote_gateway/tests/session_integration_test.py
```

## Run on the dog-side Linux computer

Choose a random shared token containing at least 16 characters and configure the
SDK return address to the dog-side computer, not the Android controller:

```bash
export DUOJIN_REMOTE_TOKEN='replace-with-a-random-secret'
./build/l1w-remote-gateway/duojin_l1w_remote_gateway \
  --local-ip 192.168.234.234 \
  --robot-ip 192.168.234.1 \
  --listen-port 46000
```

Only TCP port `46000` needs to be reachable from the Retroid Pocket 4. The SDK
UDP state stream and all calls to `move`, `crawl`, `cancelCrawl`, `climb`,
`cancelClimb`, `standUp`, `lieDown`, and `passive` remain local to
this service.

The supported discrete actions are `stand_up`, `lie_down`, and `crawl`.
The gateway rejects another ordinary action while one is queued or executing;
STOP remains available. The handshake advertises `action_results`, and telemetry
includes the dispatched request sequence and SDK return outcome for the owning
session. An SDK acceptance is not proof of a completed physical posture.
The `lie_down_active` guard records an SDK-accepted lie-down and remains in
force across client replacement and temporary SDK disconnects until a stand,
crawl, or passive command is accepted. Nonzero motion is not sent to the SDK
while this guard is active. SDK disconnection and reconnection discard outstanding motion
targets; new input is required after recovery.
`lie_down` invokes the SDK's stationary posture; `crawl` enters low-posture
locomotion and routes subsequent stick velocities through the SDK's crawl method
for the current session. Standing, stopping, or losing that session exits the
crawl mode. The session-scoped `crawl_session_active` telemetry identifies an
SDK-accepted manual crawl even if the robot reports an undocumented control
mode. It is false for a replacement session or a latched STOP. Crawl velocities
are limited to the SDK's documented ranges.
The SDK's successful return reports acceptance, not confirmed physical pose.
The companion app's lock and stay commands are not advertised because they
have no verified equivalent in this SDK and the runtime rejects app commands
while SDK control is active.

The token authenticates control ownership but does not encrypt traffic. Operate
the gateway only on a dedicated robot WLAN or add a VPN before using an
untrusted network. A software stop over Wi-Fi is not a replacement for an
independent physical emergency stop.

Mapping and navigation use a separate ROS node from
`duojin_l1w_remote_bridge`. That node listens only on loopback TCP `46010` and
downsamples ROS maps, paths and point clouds for the handheld. The gateway is
the only client and forwards authenticated workflow commands and display data;
the bridge port must not be exposed on the robot WLAN.

## Dog-side program menu

Set `DUOJIN_PROGRAM_CATALOG` to a dog-local JSON catalog. The Android client can
only send a catalog ID plus `start` or `stop`; it cannot send a command line.

```bash
export DUOJIN_PROGRAM_CATALOG="$PWD/config/l1w-programs.json"
./scripts/run_l1w_remote_gateway_host.sh
```

The supplied catalog exposes mapping and navigation. Only one managed program
can run at a time. Navigation is marked `exclusive_sdk`: the gateway latches
soft e-stop, sends neutral commands, releases its SDK object, and only then
starts the ROS launch process. When navigation exits, the gateway reacquires
the SDK and keeps soft e-stop latched until the operator explicitly clears it.

Run the program-enabled gateway in an environment where `/opt/ros/humble` and
the DuoJin ROS install have been sourced. The compact gateway Docker image does
not contain the ROS navigation workspace and is intended for manual remote
control only.

The host launcher also starts the installed Robot Forward sensor bridge when it
is not already running, so mapping receives `/front_lidar` and
`/front_lidar/imu`. Set `DUOJIN_ROBOT_FORWARD_ENABLED=0` only when another
service owns that process. The APK reports raw LiDAR, IMU, and `/world_points`
readiness separately to make sensor-versus-SLAM failures visible.

## Battery-box monitoring over USB

The gateway can read the existing `Paw/firmware/battery_diagnostic/battery_diagnostic.ino`
USB serial output. Configure the actual robot-side serial device (prefer a stable
`/dev/serial/by-id/...` path when available):

```bash
export DUOJIN_BATTERY_SERIAL_DEVICE=/dev/serial/by-id/your-battery-device
./scripts/run_l1w_remote_gateway_host.sh
```

The gateway service account needs access to the serial device. For the Docker
launcher, set the same variable in the launching shell; it maps that device into
its container. A container may need restarting after a USB reconnect if the host
assigns a different device node. Do not run another serial monitor at the same
time. The sensor is optional and never changes robot motion or STOP behavior.

The reader accepts the current diagnostic firmware's 115200-baud text format.
It forwards voltage, shunt voltage, estimated current and power, and (when
fresh) the D7 level. Sensor errors, disconnects, or three seconds without a
valid measurement mark the reading unavailable; old gateways omit this data.
The diagnostic firmware assumes a 0.015 Ω shunt, so current and power are only
estimates until the installed shunt is verified. D7 is a raw input, not a
confirmed MOS or emergency-stop state. The diagnostic sketch does not configure
the INA238 ADC; an incompatible conversion mode is reported as unavailable.
The runtime firmware on the device and real wiring still need verification.

## Mapping and navigation availability

Mapping and navigation are disabled by default. The gateway rejects start and
navigation-goal requests from both current and older clients, including direct
program start requests. Stop, cancel and navigation safety-lock requests remain
available so an existing task can still be stopped or locked. Existing processes
on the robot are not stopped merely by changing this source. An operator can
explicitly opt in at gateway startup with `DUOJIN_ENABLE_MAPPING_NAVIGATION=1`;
the DPilot UI in this build still presents these features as unavailable.
