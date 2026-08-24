# L1W Remote ROS Bridge

This node is launched only with the managed mapping or navigation workflow. It
subscribes to robot-local ROS data, downsamples it for the 1334x750 handheld,
and exposes a newline-delimited JSON stream on `127.0.0.1:46010`. The remote
gateway is the only allowed client; the port is never exposed on the robot WLAN.

Mapping publishes the live `/world_points` scan as XYZ triples, a bounded
three-dimensional voxelized preview, pose and trajectory. Navigation publishes
`/map`, `/aligned_points`, pose,
planned path and Nav2 status. Commands are limited to mapping state changes,
the navigation safety latch, latest-valid-`NavigateToPose` goal replacement,
and cancellation.

The mapping save acknowledgement is emitted only after `map.pcd`, `map.pgm`,
`map.yaml`, and `map.txt` have all been replaced with non-empty files under
`$HOME/.jszr/map`. The output directory can be overridden with the
`map_output_dir` ROS parameter. A save that does not finish within 45 seconds is
reported as failed instead of being shown as a successful request.
