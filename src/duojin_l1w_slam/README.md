# duojin_l1w_slam

This package is the supported mapping entry point for L1W. It keeps the vendor
`robot_slam` implementation while owning the real-robot topics, clock policy,
compute/quality tradeoffs and map-export filtering.

```bash
ros2 launch duojin_l1w_slam slam.launch.py
ros2 service call /slam_state_service robots_dog_msgs/srv/MapState "{data: 3}"
```

After completing a closed loop at low speed, save the map:

```bash
ros2 service call /slam_state_service robots_dog_msgs/srv/MapState "{data: 5}"
```

Before approving a map, inspect both the PCD and PGM for doubled walls, loop
closure discontinuities, missing thin obstacles and a consistent origin. The
configured time offset, extrinsics and PCD-to-PGM height band are engineering
defaults until they are measured on the installed sensor.

