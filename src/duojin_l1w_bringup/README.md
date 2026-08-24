# duojin_l1w_bringup

This package is the system-level navigation entry point. A single approved map
bundle supplies both the localization PCD and the navigation YAML:

```bash
ros2 launch duojin_l1w_bringup navigation.launch.py \
  map_bundle:=/home/jszr/l1w-maps/default/current
```

Startup is intentionally gated:

1. Validate the complete bundle and approval record.
2. Start the robot state agent, obstacle projection and localization.
3. Load the bundle PCD and check the vendor service response.
4. Request localization `READY` and wait for status `2` or `3`.
5. Only then start the safety supervisor and navigation stack.

Any map rejection, timeout, `LOST` status or loader process failure shuts down
the launch. The safety supervisor still starts with software emergency stop
active; this launch never releases it.

Use `start_robot_agent:=false` or the other `start_*` arguments only when that
component is already managed by a verified external supervisor.

## Record localization quality

Capture representative static, normal-route, repetitive-geometry, obstruction
and relocalization trials:

```bash
ros2 run duojin_l1w_bringup l1w-quality-recorder --ros-args \
  -p duration_sec:=300.0 \
  -p output_path:=/home/jszr/l1w-test-results/quality.json
```

The atomic JSON report contains scan-matching error and inlier-fraction
quantiles, localization status counts, invalid samples and the result of
evaluating every sample against the configured full-speed/stop bands. The
report is tuning evidence, not permission to derive safety thresholds from one
run.

## Verify mapping sensor timing

Before changing SLAM to ACTIVE:

```bash
ros2 run duojin_l1w_bringup l1w-sensor-preflight --ros-args \
  -p report_path:=/home/jszr/l1w-test-results/sensor-preflight.json
```

The command returns nonzero when LiDAR/IMU timestamps do not advance, observed
frequencies are too low, raw clouds are sparse, header ages are excessive, or
nearest LiDAR/IMU stamps differ beyond the configured limit. It writes the
full evidence report whether the gate passes or fails.

