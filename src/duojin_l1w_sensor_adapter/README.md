# DuoJin L1W Sensor Adapter

This package makes the navigation obstacle source explicit. It projects
`/front_lidar` (`sensor_msgs/PointCloud2`) into `/laser_scan`
(`sensor_msgs/LaserScan`) with the standard ROS 2
`pointcloud_to_laserscan` node.

```bash
sudo apt-get install ros-humble-pointcloud-to-laserscan
colcon build --packages-select duojin_l1w_sensor_adapter
source install/setup.bash
ros2 launch duojin_l1w_sensor_adapter lidar_to_laserscan.launch.py
```

The projection is evaluated in `base_link`, so a timestamp-correct transform
from the incoming cloud frame to `base_link` is mandatory. The configured
height and range limits are initial engineering defaults, not a completed
safety calibration. The `0.20 m` minimum range deliberately stays below the
software stop distances so a nearby obstacle cannot disappear from the scan.
The TF queue retains only the latest cloud; missing transforms therefore cause
freshness-gate stops instead of delayed obstacle observations. Measure the
installed LiDAR transform and validate the body, ground, low-obstacle and
overhang cases on the real robot before enabling autonomous motion.
