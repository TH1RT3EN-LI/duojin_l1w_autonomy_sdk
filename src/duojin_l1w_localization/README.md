# DuoJin L1W Localization Integration

This package wraps the existing `localization` executable with the L1W topic
and frame contract:

- point cloud: `/front_lidar`;
- LiDAR IMU: `/front_lidar/imu`;
- localization observation: `/odom/localization_odom` with `map` parent and
  `base_link` child;
- TF ownership: the vendor node does not publish TF;
- global correction: `map_odom_corrector` combines the map-frame localization
  observation with the timestamp-matched `odom -> base_link` transform and is
  the sole publisher of `map -> odom`.

The corrector publishes only while `/localization_info` is fresh and reports
status 2 (initialized) or 3 (normal). It therefore cannot silently replace a
missing continuous odometry source with an identity transform.
