# L1W Console

Qt 6 / Qt Quick desktop console for the DuoJin L1W. The application contains a
real Genisom L1W SDK backend. Telemetry and camera output remain empty until a
robot connection is active.

## Build

### Docker (recommended)

Docker keeps Qt, CMake and multimedia dependencies out of the host system. From
the repository root, build the default runtime image:

```bash
docker build -t duojin-l1w-console .
```

The default base is Ubuntu 22.04, which is compatible with the bundled binary
SDK and ROS 2 Humble. The image builds the Lite `robots_dog_msgs` interfaces and
the L1W map-bundle validator, and uses `rmw_zenoh_cpp` for live SLAM data.
Override `UBUNTU_VERSION` only after confirming the SDK, ROS and Qt packages on
the selected distribution.

Run it on a Linux desktop through X11/XWayland. Host networking is required so
the SDK can receive UDP state packets and reach the robot's RTSP stream. The
convenience script also mounts the application configuration and screenshot
directories so they survive `--rm` container runs:

```bash
./scripts/run_l1w_console_docker.sh
```

On first launch it creates:

- `~/.config/duojin-l1w/l1w-console.ini` for network and camera settings;
- `~/Pictures/L1W Screenshots` for screenshots.

Both paths can be overridden with `DUOJIN_L1W_CONFIG_DIR` and
`DUOJIN_L1W_SCREENSHOT_DIR`. The image name can be overridden with
`DUOJIN_L1W_IMAGE`. The equivalent full command is:

```bash
docker run --rm \
  --gpus all \
  --network host \
  --user "$(id -u):$(id -g)" \
  -e DISPLAY \
  -e XAUTHORITY=/tmp/.docker-xauthority \
  -e NVIDIA_DRIVER_CAPABILITIES=graphics,video,utility \
  -v /tmp/.X11-unix:/tmp/.X11-unix:ro \
  -v "${XAUTHORITY:-$HOME/.Xauthority}:/tmp/.docker-xauthority:ro" \
  -v "${XDG_CONFIG_HOME:-$HOME/.config}/duojin-l1w:/config" \
  -v "$HOME/Pictures/L1W Screenshots:/screenshots" \
  -v "$HOME/.ssh:/ssh:ro" \
  duojin-l1w-console
```

No Qt or compiler packages are installed on the host. The host only needs
Docker and an existing graphical session. `~/.ssh` is optional for robot
control, but is required by the SLAM page's NX process buttons. It is mounted
read-only and no private key is copied into the image. The image supports the
repository's bundled `amd64` and `arm64` SDK libraries when built natively for
either architecture.

For an interactive image containing the complete compiler and Qt development
environment, build the extensible development target:

```bash
docker build --target development -t duojin-l1w-dev .
docker run --rm -it duojin-l1w-dev
```

Additional packages can be layered in a downstream Dockerfile based on the
`development` target. For quick experiments, the build arguments
`EXTRA_APT_PACKAGES` and `EXTRA_RUNTIME_APT_PACKAGES` are also available.

### Native build

The helper scripts expect a private Qt 6 installation under
`~/.local/opt/qt6-l1w`. When that environment is available, build and start
with:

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
  qt6-base-dev qt6-declarative-dev qt6-multimedia-dev qt6-quick3d-dev \
  libqt6svg6 libgstreamer1.0-dev libgstreamer-plugins-base1.0-dev \
  fonts-noto-cjk \
  qml6-module-qtqml-workerscript qml6-module-qtquick-controls \
  qml6-module-qtquick-templates qml6-module-qtmultimedia \
  gstreamer1.0-plugins-good gstreamer1.0-libav
```

Configure and build from the repository root:

```bash
cmake -S src/duojin_l1w_control_gui -B build/l1w-console \
  -DCMAKE_BUILD_TYPE=Release
cmake --build build/l1w-console -j
./build/l1w-console/duojin_l1w_console
```

The native build also needs ROS 2 Humble, `rmw_zenoh_cpp`, and a built and
sourced `robots_dog_msgs` package. The Docker build handles these requirements
automatically.

The build selects the bundled `x86_64` or `aarch64` L1W SDK automatically and
copies its shared library beside the executable.

## Configuration

Settings are loaded automatically at startup from an INI file and written back
immediately when changed in the UI. Resolution order is:

1. `--config /path/to/l1w-console.ini`;
2. the `DUOJIN_L1W_CONFIG` environment variable;
3. the platform application configuration directory.

The Docker image always uses `/config/l1w-console.ini`. A starter file is
provided at [`config/l1w-console.ini`](../../config/l1w-console.ini).

## SLAM and localization page

Select **建图定位** in the top bar to open the Lite operations page. The
algorithms remain on the robot's Jetson NX; the console only subscribes to ROS
2 data and renders it locally. It displays:

- current and locally accumulated `/world_points` point clouds;
- SLAM `/slam_odom` and `/path`;
- localization `/aligned_points`, `/global_map_points`, and
  `/odom/localization_odom`.

The local accumulated preview is voxel-filtered, bounded to 220,000 points,
and can be cleared without changing the map or state on the NX. The panel on
the right exposes the Lite process commands (Zenoh router, robot forward,
SLAM, localization, navigation) over passwordless SSH and invokes the mapping,
save, load-map, and localization state services directly over ROS 2.

### Prepare the NX workspace

The configured workspace must contain this repository's
`vendor/genisom_roamerx_open` tree and be built on the NX. For the default
configuration, synchronize it from the development machine and rebuild:

```bash
rsync -av vendor/genisom_roamerx_open/ \
  jszr@192.168.20.202:/home/jszr/zsibot_roamerx_lite/

rsync -av src/duojin_l1w_{bringup,localization,map_manager,motion,navigation,safety,sensor_adapter,slam}/ \
  jszr@192.168.20.202:/home/jszr/zsibot_roamerx_lite/src/

ssh jszr@192.168.20.202
sudo apt-get install \
  ros-humble-pcl-conversions \
  ros-humble-pcl-ros \
  ros-humble-pointcloud-to-laserscan \
  ros-humble-tf2-eigen
cd /home/jszr/zsibot_roamerx_lite
source /opt/ros/humble/setup.bash
colcon build --symlink-install
```

This build installs the repository-owned `duojin_l1w_slam/slam.launch.py`.
It launches headlessly by default with the L1W topics and map filtering. The
console replaces RViz for visualization, so no display server is required on
the NX.

Saving a map now writes the legacy files and publishes an immutable draft map
bundle under `[slam] mapBundleRoot/mapSite/<map_id>`. The bundle contains the
localization PCD, navigation YAML/PGM, trajectory, sensor calibration snapshot,
empty route/keepout assets, and a manifest with SHA-256 checksums. A draft is
deliberately not used by localization or navigation until an operator validates,
approves, and activates it on the NX:

```bash
source /opt/ros/humble/setup.bash
source /home/jszr/zsibot_roamerx_lite/install/setup.bash

MAP_BUNDLE=/home/jszr/l1w-maps/default/<map_id>
ros2 run duojin_l1w_map_manager l1w-map-bundle validate "$MAP_BUNDLE"
ros2 run duojin_l1w_map_manager l1w-map-bundle approve \
  "$MAP_BUNDLE" --reviewer operator-name
ros2 run duojin_l1w_map_manager l1w-map-bundle activate "$MAP_BUNDLE"
```

Both localization and navigation resolve the same approved `current` bundle
through `duojin_l1w_bringup`. Checksum mismatches, malformed maps, rejected
map-load responses, incomplete assets and unapproved drafts are rejected before
navigation starts.

Navigation now starts the repository-owned
`duojin_l1w_sensor_adapter`, which projects `/front_lidar` to `/laser_scan`.
Before the navigation process is allowed to start, the console requires a live
scan, `/state/odom`, and the complete `map -> odom -> base_link` TF chain.
`duojin_l1w_navigation` overlays the vendor parameters with real time,
`/state/odom`, Omni MPPI and conservative velocity limits without launching the
legacy UDP bridge. Commands follow
`/cmd_vel/nav -> duojin_l1w_safety -> /motion/cmd_vel_safe ->
l1w_robot_agent`; the software E-stop starts active after every safety-node
restart and must be explicitly released on site. These are fail-closed
integration gates, not proof of physical safety. The projection height,
footprint, covariance, tilt and stopping distances all require L1W validation.

Configure passwordless SSH once on the host, then verify it before opening the
console:

```bash
ssh-keygen -t ed25519
ssh-copy-id jszr@192.168.20.202
ssh jszr@192.168.20.202 true
```

The NX must allow TCP port 7447 from the console machine. Keep the same
`ROS_DOMAIN_ID` (default `24` for the deployed L1W NX) on both sides. The page defaults to
`tcp/192.168.20.202:7447`; after changing the host, endpoint, or domain in the
configuration panel, press **重连 ROS**. Command logs on the NX are stored in
`~/.ros/l1w-console/`.

The `[slam]` section in the INI file controls the NX host/user/workspace, SSH
port, ROS domain, Zenoh endpoint, legacy SLAM output path, map bundle root/site,
and calibration snapshot. All process actions are an explicit allowlist; the UI
does not expose an arbitrary remote shell.

## Robot and camera

- Open **设置** to configure the local IP, robot IP and UDP port, then use the
  **连接** button in the top bar. Before the SDK starts, the console checks the
  local address, UDP port availability, robot reachability and the robot's UDP
  43997 motion-control listener; if the SDK state stream still times out, the
  top bar reports the robot-side configuration and service checks required.
- The robot must send its SDK state stream back to the same local IP and port.
- The center video panel opens the robot's onboard RTSP stream directly at
  `rtsp://<robot-ip>:8554/test`; local camera devices are never accessed. Its
  dedicated low-latency GStreamer path uses UDP with no jitter buffer or clock
  wait, disables retransmission, and keeps at most one pending decoded frame so
  stale video cannot accumulate behind the live stream.
- Use **重连** on the video panel to force the RTSP pipeline to reload. **截图**
  saves the current frame as a timestamped PNG; its default directory can be
  changed under **设置 → 截图保存位置**.
- **信号** is the signal quality of the control computer's active Linux Wi-Fi
  interface, read from `/proc/net/wireless`.

Motion commands are repeated while a direction is held and a zero-velocity
command is sent on release. The motion panel can switch between normal movement
and the SDK's low-posture crawl mode; crawl commands use the SDK limits of
3.00 m/s forward, 0.50 m/s lateral, and 1.00 rad/s yaw, and leaving the mode calls
`cancelCrawl()`. Disconnecting from the toolbar requires confirmation;
the console cancels active motion, sends the SDK passive-mode command as a soft
emergency stop, and only then releases the SDK connection. The same safety
sequence runs during normal application shutdown. Unexpected connection loss is
reported in a modal dialog. This is only the intentionally small first safety
layer; a process-independent watchdog is not included yet.

Third-party artwork and component notices are listed in
[`THIRD_PARTY_NOTICES.md`](THIRD_PARTY_NOTICES.md).

## Live 3D model

The right-side telemetry panel renders the L1W model from `Paw/L1-W` with Qt Quick 3D. Its
URDF hierarchy maps `FAR/FBL/RAR/RBL` to `FR/FL/RR/RL`, and the 16 live joint
angles drive the ABAD, HIP, KNEE and FOOT nodes at the telemetry rate. Live
roll, pitch and yaw rotate the body in the fixed ground/camera frame, while
wheel forward kinematics keeps the lowest tyre tread on the ground plane. Drag
the model to orbit it and click the reset button to restore the default view.

The checked-in `.mesh` files are reduced runtime assets. To regenerate them
after updating the source URDF or STL files, rebuild the development image and
run the importer from the repository root:

```bash
docker build --target development -t duojin-l1w-dev .
docker run --rm \
  --user "$(id -u):$(id -g)" \
  -e HOME=/tmp \
  -v "$(dirname "$PWD"):/workspace/forge" \
  -w /workspace/forge/duojin_l1w_autonomy_sdk \
  duojin-l1w-dev \
  bash src/duojin_l1w_control_gui/tools/import_l1w_model.sh \
    /workspace/forge/Paw/L1-W
```
