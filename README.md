# duojin_l1w_autonomy_sdk

Autonomy SDK for the DuoJin L1W quadruped robot.

## Scope

- Robot hardware integration
- High-level motion control
- SLAM and localization
- Autonomous navigation
- Vision-language navigation
- Robot interfaces and bringup

## Repository structure

```text
duojin_l1w_autonomy_sdk/
├── vendor/
│   ├── genisom_l1_sdk_old/       # Original low-level robot SDK
│   └── genisom_roamerx_open/     # Original RoamerX project
├── src/
│   ├── duojin_l1w_interfaces/    # ROS messages, services and actions
│   ├── duojin_l1w_bringup/       # Robot startup and system integration
│   ├── duojin_l1w_description/   # URDF, meshes and TF configuration
│   ├── duojin_l1w_slam/          # Mapping
│   ├── duojin_l1w_localization/  # Localization
│   ├── duojin_l1w_map_manager/   # Versioned map bundle validation/activation
│   ├── duojin_l1w_sensor_adapter/ # PointCloud2 to LaserScan projection
│   ├── duojin_l1w_navigation/    # Planning and navigation
│   ├── duojin_l1w_vln/           # Vision-language navigation
│   └── duojin_l1w_motion/        # High-level motion SDK
├── config/
├── launch/
├── maps/
├── models/
├── scripts/
├── tools/
└── docs/
```

## Desktop control console

The Qt Quick/QML desktop console lives in
[`src/duojin_l1w_control_gui`](src/duojin_l1w_control_gui). It provides camera,
battery and Wi-Fi signal visualization, L1W telemetry, and high-level remote
control through the bundled vendor SDK. See the package README for build and
connection instructions.

## Deployment and validation

For the staged desktop, NX and real-robot procedure, see
[`docs/L1W测试部署指南.md`](docs/L1W测试部署指南.md). It separates offline
build checks, SLAM/localization validation, navigation dry-runs and approved
low-speed motion testing.
