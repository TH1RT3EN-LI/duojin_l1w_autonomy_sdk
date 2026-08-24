# DuoJin L1W Loop Closure

This package adds a conservative loop-closure backend to the vendor FAST-LIO
mapper, which otherwise has no loop detection or pose-graph optimization.

Inputs:

- `/world_points`: the current deskewed scan in the FAST-LIO world frame;
- `/slam_odom`: the matching FAST-LIO body pose.

Outputs:

- `/loop_closure/path`: the optimized keyframe trajectory;
- `/loop_closure/map_points`: the corrected, voxelized 3D map;
- `/diagnostics`: keyframe, verified-loop, fitness, and optimizer state.

Candidate generation requires spatial proximity as well as sufficient traveled
distance and keyframe separation. FastGICP must converge within fitness and
initial-guess correction gates before a single best loop edge is added. Loop
edges use a robust kernel in the sparse SE(2) pose graph.

The service `/loop_closure/save_map` writes a compressed PCD and matching
PGM/YAML grid only when `output_pcd` names an absolute `.pcd` path in an
existing staging directory. Keep it empty until the mapping transaction has
allocated a session-specific path. All three artifacts must then pass map
bundle validation before activation.

```bash
ros2 launch duojin_l1w_loop_closure loop_closure.launch.py
```

These defaults are acceptance gates, not final calibration. Tune them from
recorded closed-loop routes and reject any map whose loop result is not
repeatable across runs.
