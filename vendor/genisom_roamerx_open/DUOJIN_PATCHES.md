# DuoJin integration patches

This directory remains an upstream RoamerX snapshot. Local changes are kept
small and recorded here until the corresponding capability is migrated into a
`duojin_l1w_*` package.

## Headless SLAM launch

`src/slam/src/launch/slam_headless.launch.py` starts only the mapping node.
The desktop Console provides visualization, so the NX does not need RViz or a
display server.

The upstream mapping reset retains its ikd-tree, accumulated save cloud and
path. The Console therefore starts each normal mapping workflow in a fresh
`robot_slam/mapping` process so a new map cannot contain scans or trajectory
points from a previous session. This workaround belongs in lifecycle
orchestration and avoids carrying an unsafe local change to the ikd-tree's
background rebuild implementation.
