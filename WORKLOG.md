# Mapping and Navigation Improvement Worklog

## 2026-07-30

### Capability mapping

- Mapping front end: vendor `robot_slam` LiDAR-inertial mapper, wrapped by
  repository-owned launch and parameters in `duojin_l1w_slam`.
- Occupancy-map generation: vendor PCD-to-PGM export, with filtering parameters
  checked against the relationship between voxel size, search radius and minimum
  neighbor count.
- Global localization: vendor NDT observation plus repository-owned
  `map_odom_corrector`.
- Navigation: vendor Navigo stack with repository-owned parameter overlay.
- Geometry guidance: `navigation-primitives` and `occupancy-map` skills; real
  L1W footprint and height thresholds still require physical measurement.

### Changes in this pass

- Add the missing supported SLAM launch/configuration boundary.
- Reject stale, unconverged and low-inlier localization matches.
- Reset cleanly after successful relocalization, reject implausible tracking
  jumps, and smooth normal `map -> odom` corrections.
- Make global planning refuse unknown cells, fix static-map transient-local
  subscription, provide footprint-aware inflation, and reduce MPPI command
  chatter and visualization load.

### Required real-robot evidence

- Timestamp offset and LiDAR/IMU extrinsics from a stationary and repeated-loop
  mapping run.
- Saved PCD/PGM alignment, thin-obstacle retention and map origin consistency.
- NDT matching-error/inlier distributions in open, repetitive and cluttered
  areas before tightening thresholds.
- Measured footprint, stopping distance and route success at each approved speed.

### Quality-aware runtime and artifact gate

- The safety supervisor now stops on stale/unconverged scan matching and scales
  all commanded axes between configurable matching-error and inlier thresholds.
- Map approval now parses the PCD header and payload presence, validates the
  complete PGM payload and occupied/free classes, checks ROS map thresholds and
  origin geometry, and parses calibration YAML plus route/keepout GeoJSON.
- Matching thresholds remain initial values. Record their distributions from
  representative bags before changing the stop/full-speed bands.

### Approved-map system bringup

- `duojin_l1w_bringup` resolves localization PCD and navigation YAML from the
  same approved bundle.
- The loader checks both vendor service responses, requests `READY`, and waits
  for initialized/tracking status before safety and navigation are launched.
- The desktop console uses the same response-checking loader instead of shell
  service calls whose exit status does not represent `response.success`.
- Docker now builds the vendor localization message/runtime package and its
  registration dependencies required by the quality-aware nodes.

### Default workflow alignment

- Console mapping now starts `duojin_l1w_slam/slam.launch.py`, so interactive
  mapping uses the same topics, filtering and export settings as the supported
  command-line path.
- Map bundles record the repository-owned SLAM wrapper and configuration
  version rather than a stale vendor configuration path.
- NX deployment instructions now include all eight repository packages and the
  vendor registration dependencies required by scan-matching quality gates.

### Open-space scan handling

- Positive-infinity LaserScan samples are treated as observed free space, as
  configured by `pointcloud_to_laserscan`, instead of making an open scene look
  like a failed scan.
- A separate fresh, structurally complete `/front_lidar` PointCloud2 with a
  configurable minimum point count is required, so an empty upstream cloud
  cannot masquerade as all-clear LaserScan output.
- Calibrate the minimum point count from the lowest-return valid environment
  and inject empty, truncated, frozen and all-infinity inputs before approval.

### Localization-loadable PCD gate

- Map approval now validates complete ASCII or binary PCD records using the
  declared field sizes, types, counts and payload length.
- It parses finite `x/y/z` values and proves at least 1000 distinct 0.3 m
  voxels, matching the vendor localization load-time gate.
- `binary_compressed` is rejected because the production SLAM writes binary
  PCD and the approval path must reproduce the runtime voxel evidence.

### Cross-format map geometry

- PCD validation now scans all finite coordinates and records exact XYZ bounds.
- The ROS grid's four world-space corners, including origin yaw, must remain
  inside the localization PCD's XY coverage with a two-cell/0.1 m tolerance.
- This rejects PCD and PGM/YAML files accidentally mixed from different map
  runs even when every individual file and checksum is otherwise valid.

### Localization quality evidence

- `l1w-quality-recorder` captures matching error, inlier fraction, convergence
  and localization status into an atomic JSON report.
- Reports include deterministic p01-p99 distributions and classify samples
  against the active full-speed/limited/stop bands.
- Collect separate reports for static, nominal route, repetitive geometry,
  partial occlusion, deliberate initial-pose error and relocalization before
  changing the map-correction or safety thresholds.

### Costmap clearing contract

- The local obstacle layer marks to 8.0 m and raytraces free space to 8.5 m;
  clearing can therefore remove every obstacle the layer is allowed to mark.
- `/laser_scan`, LaserScan data type, marking, clearing and positive-infinity
  free-space semantics are forced by the repository overlay.
- Local and global footprints receive 0.05 m padding until the physical dynamic
  envelope is measured.

### Mapping sensor preflight

- `l1w-sensor-preflight` measures LiDAR/IMU header monotonicity, median
  frequency, header age, nearest timestamp offset and raw point count.
- The GUI now requires this gate to pass before requesting SLAM ACTIVE and
  writes a JSON report for both pass and failure outcomes.
- Defaults are 30 LiDAR samples, 5 Hz LiDAR, 50 Hz IMU, 20 ms paired-stamp
  p95, 0.5 s header-age p95 and 100 points per cloud; calibrate against the
  installed driver without weakening the monotonicity requirement.
