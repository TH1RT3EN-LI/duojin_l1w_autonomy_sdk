# L1W Remote Gateway

The gateway is the only process allowed to call the Genisom L1W SDK. Remote
clients submit replaceable velocity targets; the gateway publishes them to the
SDK at 20 Hz and drops them after a maximum 500 ms lease. A disconnected client,
expired lease, new controller session, or latched soft emergency stop produces a
neutral command on the robot-side worker.

## Build

```bash
cmake -S src/duojin_l1w_remote_gateway -B build/l1w-remote-gateway \
  -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build/l1w-remote-gateway
ctest --test-dir build/l1w-remote-gateway --output-on-failure
```

The host needs `nlohmann-json3-dev`, a C++17 compiler, CMake, and Ninja.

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
`cancelClimb`, `standUp`, `lieDown`, `shakeHand`, and `passive` remain local to
this service.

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
