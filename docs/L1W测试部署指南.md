# DuoJin L1W SLAM 与自主链路测试部署指南

> 文档状态：工程测试版  
> 基线日期：2026-07-25  
> 适用环境：Ubuntu 22.04、ROS 2 Humble、DuoJin L1W、机器人 NX、桌面 Console  
> 适用范围：建图、地图发布、定位、TF、二维导航和首版软件安全链

## 1. 目的与验收边界

本文说明如何把当前仓库部署到机器人 NX 和桌面测试机，并按风险从低到高验证：

1. 源码和容器离线构建；
2. NX 软件包安装与 ROS 接口；
3. LiDAR/IMU 和厂商状态；
4. SLAM 建图与地图包发布；
5. PCD 定位及 `map → odom → base_link`；
6. 导航和安全命令链；
7. 最后才进行受控低速实机运动。

“构建成功”“节点启动”和“机器人可安全自主运行”是三个不同结论。只有完成
第 13 节的现场验收，才可以把测试结果标记为实机通过。

本文不授权在沟、坑、断崖、楼梯、交通区域或人员混行区域测试。当前系统尚不
承诺可靠负障碍检测和完整三维身体净空。

架构责任边界和设计依据见[《L1W 自主系统总体架构设计》](./L1W自主系统总体架构设计.md)；
现有主机、网络和 vendor 耦合见[《主机耦合与系统架构》](./主机耦合与系统架构.md)。

## 2. 默认部署拓扑

| 设备 | 默认地址 | 职责 |
|---|---|---|
| L1W 控制器 | `192.168.20.201` | `mc_ctrl`、传感器和高层运动执行 |
| 机器人 NX | `192.168.20.202` | ROS 2、Zenoh、SLAM、定位、导航、安全和 Robot Agent |
| 桌面测试机 | `192.168.20.169` | Console、SSH 编排、可视化和测试记录 |

默认 NX 工作区：

```text
/home/jszr/zsibot_roamerx_lite
```

默认运行契约：

```text
/front_lidar + /front_lidar/imu
                 │
                 ├── robot_slam ──► map.pcd + map.pgm + map.yaml
                 │
                 └── localization ──► map 中的 base_link 观测

L1W SDK ──► l1w_robot_agent ──► /state/odom + odom→base_link

定位观测 + odom→base_link ──► map_odom_corrector ──► map→odom

robot_navigo ──► /cmd_vel/nav
                      │
                      ▼
             safety_supervisor
                      │ /motion/cmd_vel_safe
                      ▼
               l1w_robot_agent
```

硬性约束：

- `vel_cmd_udp_pub` 和其他旧运动桥不得与 `l1w_robot_agent` 同时运行；
- `/motion/cmd_vel_safe` 只能由安全监督器发布；
- 软件急停在安全节点每次启动后默认激活；
- Console 连接 NX Robot Agent 时，不得再点击 GUI 的“连接机器人”启动桌面 SDK 直连；
- 地图必须经过校验、人工审核和激活，定位与导航不得分别选择 PCD 和 YAML。

## 3. 测试分级

| 级别 | 内容 | 是否允许机器人运动 |
|---|---|---|
| D0 | 桌面构建、单元测试、Console 启动 | 否 |
| D1 | NX 部署、包发现、网络和传感器检查 | 否 |
| D2 | Robot Agent 状态、SLAM 静态/动态建图 | 仅人工受控建图运动 |
| D3 | 地图包、定位和 TF 验证 | 否 |
| D4 | 导航 dry-run，软件急停保持激活 | 否 |
| D5 | 封闭区域低速运动和故障注入 | 是，需现场审批 |

每一级必须保存测试证据并通过后才能进入下一级。任何一级失败都应回到安全状态，
不得通过关闭健康门禁继续测试。

## 4. 现场安全前置条件

进入 NX 或实机测试前，逐项确认：

- 物理急停可用，现场人员知道触发方法；
- 至少两人参与：一人操作，一人监护急停和环境；
- 机器人位于封闭、近似平整、无人员穿行的区域；
- 测试区前后左右至少留有根据实测制动距离确定的安全余量；
- 电池状态足以完成本轮测试；
- 首次命令链验证时使用支撑架，或保持机器人不能产生平移；
- 已确认 `passive`、物理急停和通信超时在该台实机上的真实行为；
- 已记录机器人、NX 和桌面的 IP、网卡、ROS Domain、软件版本；
- 解除软件急停前，旧 UDP 桥和桌面 SDK 直连均已停止。

出现以下任一情况必须立即停止：

- TF 出现双父节点或跳变；
- 定位状态不是 `2` 或 `3`；
- LiDAR、IMU、里程计或定位数据过期；
- `/motion/cmd_vel_safe` 存在多个发布者；
- Robot Agent 或安全节点异常退出；
- 机器人姿态、振动、制动距离或运动方向与预期不一致；
- 环境中出现人员、车辆、负障碍或未经标定的障碍类型。

## 5. D0：桌面离线构建与测试

在仓库根目录记录版本：

```bash
git rev-parse HEAD
git status --short
uname -m
docker version
```

若工作区有未提交修改，应把 `git status --short` 连同测试报告保存，不能只记录
HEAD。

构建完整 builder：

```bash
docker build \
  --target builder \
  -t duojin-l1w-builder-test \
  .
```

运行当前八个自有 ROS 包的测试：

```bash
docker run --rm --entrypoint bash \
  duojin-l1w-builder-test -lc '
source /opt/ros/humble/setup.bash
source /opt/duojin-ros/setup.bash
colcon --log-base /tmp/duojin-test-log test \
  --base-paths \
    /workspace/src/duojin_l1w_bringup \
    /workspace/src/duojin_l1w_localization \
    /workspace/src/duojin_l1w_map_manager \
    /workspace/src/duojin_l1w_motion \
    /workspace/src/duojin_l1w_navigation \
    /workspace/src/duojin_l1w_safety \
    /workspace/src/duojin_l1w_sensor_adapter \
    /workspace/src/duojin_l1w_slam \
  --build-base /tmp/duojin-ros-build \
  --install-base /opt/duojin-ros \
  --merge-install
colcon test-result \
  --test-result-base /tmp/duojin-ros-build \
  --verbose
'
```

测试数量随包和用例增加，以当次 `colcon test-result` 为准；错误和失败必须为零。

Console 无头冒烟测试：

```bash
docker run --rm --entrypoint bash \
  -e QT_QPA_PLATFORM=offscreen \
  -e QSG_RHI_BACKEND=software \
  duojin-l1w-builder-test -lc '
source /opt/ros/humble/setup.bash
source /opt/duojin-ros/setup.bash
timeout 6 /workspace/build/l1w-console/duojin_l1w_console \
  --config /workspace/config/l1w-console.ini
test "$?" -eq 124
'
```

`timeout` 返回 `124` 表示应用持续运行到测试主动结束。日志中不得出现
`QQmlApplicationEngine failed`、QML 组件加载失败或 ROS 包缺失。

D0 通过条件：

- Docker builder 成功；
- ROS 测试零失败；
- Console 能完成无头启动；
- `git diff --check` 无空白错误；
- 已保存版本号和测试日志。

## 6. 将代码同步到 NX

以下命令在桌面仓库根目录执行。先设置本轮变量：

```bash
export L1W_NX_TARGET=jszr@192.168.20.202
export L1W_NX_WORKSPACE=/home/jszr/zsibot_roamerx_lite
export L1W_RUN_ID="$(date -u +%Y%m%dT%H%M%SZ)"
```

检查 SSH 与时间：

```bash
ssh -o BatchMode=yes -o ConnectTimeout=6 \
  "${L1W_NX_TARGET}" \
  "hostname; uname -m; date -u; test -d '${L1W_NX_WORKSPACE}'"
```

NX 应为 `aarch64` 或仓库 SDK 支持的架构。桌面和 NX 应启用 NTP/chrony；若时钟
未同步，先修复时钟，不要用放宽时间阈值掩盖问题。

### 6.1 备份当前 NX 配置

在 NX 建立本轮记录目录：

```bash
ssh "${L1W_NX_TARGET}" "
set -e
mkdir -p /home/jszr/l1w-test-results/${L1W_RUN_ID}/pre-deploy
cp -a \
  '${L1W_NX_WORKSPACE}/src/duojin_l1w_slam/config/slam.yaml' \
  /home/jszr/l1w-test-results/${L1W_RUN_ID}/pre-deploy/
"
```

若 NX 已经存在同名自有包，先将这些目录复制到本轮 `pre-deploy` 目录。不要使用
`rsync --delete`，避免删除 NX 上现有厂商工作区内容。

### 6.2 预览并同步

需要部署的自有包：

```text
duojin_l1w_bringup
duojin_l1w_localization
duojin_l1w_map_manager
duojin_l1w_motion
duojin_l1w_navigation
duojin_l1w_safety
duojin_l1w_sensor_adapter
duojin_l1w_slam
```

先对任意一个包执行 dry-run，检查目标路径：

```bash
rsync -azn --itemize-changes \
  src/duojin_l1w_localization/ \
  "${L1W_NX_TARGET}:${L1W_NX_WORKSPACE}/src/duojin_l1w_localization/"
```

确认无误后同步全部自有包：

```bash
for package in \
  duojin_l1w_bringup \
  duojin_l1w_localization \
  duojin_l1w_map_manager \
  duojin_l1w_motion \
  duojin_l1w_navigation \
  duojin_l1w_safety \
  duojin_l1w_sensor_adapter \
  duojin_l1w_slam
do
  rsync -az --itemize-changes \
    "src/${package}/" \
    "${L1W_NX_TARGET}:${L1W_NX_WORKSPACE}/src/${package}/"
done
```

Robot Agent 构建需要仓库中与 CPU 架构匹配的厂商 SDK：

```bash
rsync -az --itemize-changes \
  vendor/genisom_l1_sdk_old/ \
  "${L1W_NX_TARGET}:${L1W_NX_WORKSPACE}/vendor/genisom_l1_sdk_old/"
```

无界面建图入口和参数已包含在同步的 `duojin_l1w_slam` 包中，不再单独修改
vendor launch 文件。

## 7. NX 依赖、配置与构建

### 7.1 安装依赖

在 NX 上执行：

```bash
sudo apt-get update
sudo apt-get install --yes \
  libeigen3-dev \
  libpcl-dev \
  python3-colcon-common-extensions \
  python3-yaml \
  ros-humble-ament-cmake-auto \
  ros-humble-diagnostic-msgs \
  ros-humble-pcl-conversions \
  ros-humble-pcl-ros \
  ros-humble-pointcloud-to-laserscan \
  ros-humble-tf2-eigen \
  ros-humble-tf2-geometry-msgs \
  ros-humble-tf2-ros
```

不要在未审核的软件源上安装同名二进制包。Vendor `robot_slam`、
`localization`、`robot_navigo` 和 `robots_dog_msgs` 应来自当前 NX 工作区。

### 7.2 修改机器参数

构建前核对：

```text
src/duojin_l1w_motion/config/robot_agent.yaml
src/duojin_l1w_slam/config/slam.yaml
src/duojin_l1w_sensor_adapter/config/lidar_to_laserscan.yaml
src/duojin_l1w_safety/config/safety.yaml
```

Robot Agent 默认参数：

```yaml
local_ip: 192.168.20.202
local_port: 43988
robot_ip: 192.168.20.201
```

必须确认机器人控制器的状态目标指向 NX 的 `local_ip:local_port`。如果机器人只
支持一个状态接收目标，桌面 Console 的 SDK 直连和 NX Robot Agent 不能同时使用。

以下参数只是初始工程值，首次部署不得直接视为量产值：

- Robot Agent 速度上限和协方差；
- LiDAR 投影高度 `0.05–1.50 m`、范围 `0.50–8.50 m`；
- 前向停车/减速距离 `0.65/1.20 m`；
- 侧向停车/减速距离 `0.40/0.75 m`；
- 谨慎/停车倾角约 `15°/25°`。

### 7.3 构建

```bash
cd /home/jszr/zsibot_roamerx_lite
source /opt/ros/humble/setup.bash

colcon list | grep -E \
  'robot_slam|localization|robot_navigo|robots_dog_msgs|duojin_l1w_'

colcon build --symlink-install \
  --packages-select \
    fast_gicp \
    ndt_omp \
    localization \
    robot_slam \
    duojin_l1w_bringup \
    duojin_l1w_localization \
    duojin_l1w_map_manager \
    duojin_l1w_motion \
    duojin_l1w_navigation \
    duojin_l1w_safety \
    duojin_l1w_sensor_adapter \
    duojin_l1w_slam

source install/setup.bash
```

如果 `robot_slam` 的依赖没有预先构建，先按 NX 原工作区流程完成 vendor 全量
构建，再执行上述选择性构建。不得通过删除依赖声明让构建“通过”。

验证包发现：

```bash
for package in \
  robot_slam \
  fast_gicp \
  ndt_omp \
  localization \
  robot_navigo \
  duojin_l1w_bringup \
  duojin_l1w_localization \
  duojin_l1w_map_manager \
  duojin_l1w_motion \
  duojin_l1w_navigation \
  duojin_l1w_safety \
  duojin_l1w_sensor_adapter \
  duojin_l1w_slam
do
  ros2 pkg prefix "${package}"
done
```

NX 单元测试：

```bash
colcon test \
  --packages-select \
    duojin_l1w_bringup \
    duojin_l1w_localization \
    duojin_l1w_map_manager \
    duojin_l1w_motion \
    duojin_l1w_navigation \
    duojin_l1w_safety \
    duojin_l1w_sensor_adapter \
    duojin_l1w_slam

colcon test-result --verbose
```

## 8. D1：通信、传感器和进程唯一性

所有终端统一环境：

```bash
source /opt/ros/humble/setup.bash
source /home/jszr/zsibot_roamerx_lite/install/setup.bash
export RMW_IMPLEMENTATION=rmw_zenoh_cpp
export ROS_DOMAIN_ID=24
export ROS_LOCALHOST_ONLY=0
# 替换为桌面第 6 节记录的同一个值
export L1W_RUN_ID=20260725T120000Z
```

物理急停必须由监护人保持在可立即触发状态，机器人应被支撑或物理约束；自主运动
保持禁用，不启动导航。若该机型在物理急停按下时仍能正常回传状态，可在本阶段保持
物理急停按下。

检查是否有旧进程：

```bash
pgrep -af \
  'vel_cmd_udp_pub|l1w_robot_agent|safety_supervisor|navigation.launch.py|navigation_bringup.launch.py'
```

此时不应存在 `vel_cmd_udp_pub`。若存在，使用 NX 原有受控停止流程：

```bash
cd /home/jszr/zsibot_roamerx_lite
bash script/bash/start_navigation.sh stop
```

再次执行 `pgrep`，确认旧桥已经退出后再继续。

启动或确认 Zenoh Router 与外部传感器桥：

```bash
mkdir -p /home/jszr/.ros/l1w-console

ros2 run rmw_zenoh_cpp rmw_zenohd \
  > /home/jszr/.ros/l1w-console/zenoh.log 2>&1 &

source /opt/robot/robot-forward/install/setup.bash
/opt/robot/robot-forward/install/robot_forward/lib/robot_forward/robot_forward \
  > /home/jszr/.ros/l1w-console/robot_forward.log 2>&1 &
```

若两者已经由 systemd 或现有编排托管，不要重复启动；应使用对应服务管理命令。

验证真实消息，而不只是话题名称：

```bash
timeout 15 ros2 topic echo /front_lidar --once
timeout 10 ros2 topic echo /front_lidar/imu --once
timeout 10 ros2 topic hz /front_lidar
timeout 10 ros2 topic hz /front_lidar/imu
```

检查内容：

- header 时间戳持续前进；
- 点云 `width × height > 0`；
- 点云字段至少有 `x/y/z`；
- IMU 四元数和加速度没有 NaN/Inf；
- 点云 frame 到 `base_link` 存在时间匹配的 TF；
- 频率和延迟符合现场记录，不出现长时间断流。

D1 通过条件：传感器消息真实有效、时间同步正常、旧运动桥不存在。

## 9. D2：Robot Agent 与 SLAM

### 9.1 Robot Agent 状态测试

保持机器人被支撑或物理约束、物理急停可立即触发，不发布速度，启动：

```bash
ros2 launch duojin_l1w_motion robot_agent.launch.py
```

另开终端检查：

```bash
timeout 10 ros2 topic echo /state/odom --once
timeout 10 ros2 topic echo /state/imu --once
timeout 10 ros2 topic echo /state/battery --once
timeout 10 ros2 topic echo /joint_states --once
timeout 10 ros2 topic hz /state/odom
timeout 10 ros2 run tf2_ros tf2_echo odom base_link
ros2 topic info /state/odom --verbose
ros2 topic info /tf --verbose
```

必须满足：

- `/state/odom` 只有 Robot Agent 一个预期发布者；
- `odom → base_link` 连续，无明显跳变；
- 四元数已归一化，无 NaN/Inf；
- 静止时速度方向、重力方向和机器人坐标轴符合约定；
- SDK 断连时诊断报错且不再接受非零命令；
- NX 上不存在第二个 SDK/UDP 运动进程。

建议记录至少 60 秒静止数据，用于估计漂移和协方差：

```bash
mkdir -p /home/jszr/l1w-test-results/${L1W_RUN_ID}/bags
timeout --signal=INT 60 ros2 bag record \
  -o /home/jszr/l1w-test-results/${L1W_RUN_ID}/bags/static-state \
  /state/odom /state/imu /joint_states /state/battery /diagnostics /tf
```

### 9.2 SLAM 静态冒烟

定位和导航应处于停止状态：

```bash
ros2 launch duojin_l1w_slam slam.launch.py
```

另开终端：

```bash
ros2 service call \
  /slam_state_service \
  robots_dog_msgs/srv/MapState \
  '{data: 3}'

timeout 10 ros2 topic echo /world_points --once
timeout 10 ros2 topic echo /slam_odom --once
timeout 10 ros2 topic echo /path --once
```

确认点云、位姿和路径持续更新，且没有黑屏依赖、RViz 依赖或传感器超时。

### 9.3 动态建图与保存

动态建图只能在已审核的平地路线进行。运动应由现场确认的人工控制通道完成；
不能为了移动机器人而重新启动旧 UDP 桥并与 Robot Agent 并行。

完成覆盖后保存：

```bash
ros2 service call \
  /slam_state_service \
  robots_dog_msgs/srv/MapState \
  '{data: 5}'
```

保存可能需要较长时间。等待文件完整落盘：

```bash
test -s /home/jszr/.jszr/map/map.pcd
test -s /home/jszr/.jszr/map/map.pgm
test -s /home/jszr/.jszr/map/map.yaml
test -s /home/jszr/.jszr/map/map.txt
```

不得在写入过程中复制或审核地图。

## 10. 地图审核、激活与回退

创建 draft：

```bash
export L1W_MAP_SOURCE=/home/jszr/.jszr/map
export L1W_MAP_ROOT=/home/jszr/l1w-maps
export L1W_MAP_SITE=default
export L1W_MAP_ID="$(date -u +%Y%m%dT%H%M%SZ)"
export L1W_CALIBRATION=/home/jszr/zsibot_roamerx_lite/src/duojin_l1w_slam/config/slam.yaml

ros2 run duojin_l1w_map_manager l1w-map-bundle create \
  --source "${L1W_MAP_SOURCE}" \
  --root "${L1W_MAP_ROOT}" \
  --site "${L1W_MAP_SITE}" \
  --map-id "${L1W_MAP_ID}" \
  --calibration "${L1W_CALIBRATION}" \
  --robot-model "DuoJin L1W" \
  --mapping-software duojin_l1w_slam \
  --mapping-version 0.1.0 \
  --height-min -0.1 \
  --height-max 2.0
```

校验 draft：

```bash
export L1W_BUNDLE="${L1W_MAP_ROOT}/${L1W_MAP_SITE}/${L1W_MAP_ID}"

ros2 run duojin_l1w_map_manager l1w-map-bundle validate \
  "${L1W_BUNDLE}"
```

人工审核至少包括：

- PCD 没有大范围重影、撕裂或异常倾斜；
- PGM/YAML 原点、比例和方向与 PCD 一致；
- 墙体闭合，主要通道没有被错误占据；
- 轨迹覆盖目标运行域；
- LiDAR/IMU 外参和高度阈值属于本次建图版本；
- 地图不包含人员、车辆等明显动态残影；
- 现场名称和 `map_id` 正确。

审核人确认后才允许：

```bash
ros2 run duojin_l1w_map_manager l1w-map-bundle approve \
  "${L1W_BUNDLE}" \
  --reviewer operator-name

ros2 run duojin_l1w_map_manager l1w-map-bundle activate \
  "${L1W_BUNDLE}"

ros2 run duojin_l1w_map_manager l1w-map-bundle validate \
  "${L1W_MAP_ROOT}/${L1W_MAP_SITE}/current" \
  --require-approved
```

激活只是切换站点的 `current` 符号链接，不会删除旧地图。回退时重新验证并激活
上一个已审核 bundle；不得手工混合旧 PCD 和新 YAML。

## 11. D3：定位与 TF 验证

停止建图节点，保持 Robot Agent 的 `/state/odom` 正常。

```bash
export L1W_ACTIVE_BUNDLE="$(
  readlink -f /home/jszr/l1w-maps/default/current
)"
export L1W_ACTIVE_PCD="${L1W_ACTIVE_BUNDLE}/localization/map.pcd"

ros2 run duojin_l1w_map_manager l1w-map-bundle validate \
  "${L1W_ACTIVE_BUNDLE}" \
  --require-approved

ros2 launch duojin_l1w_localization localization.launch.py
```

另开终端等待服务并加载同一 bundle：

```bash
timeout 30 bash -c '
until ros2 service list | grep -qx /load_map_service; do sleep 1; done
'
timeout 30 bash -c '
until ros2 service list | grep -qx /localization_state/service; do sleep 1; done
'

ros2 service call \
  /load_map_service \
  robots_dog_msgs/srv/LoadMap \
  "{pcd_path: '${L1W_ACTIVE_PCD}'}"

ros2 service call \
  /localization_state/service \
  robots_dog_msgs/srv/LocalizationState \
  '{data: 2}'
```

验证：

```bash
timeout 20 ros2 topic echo /localization_info --once
timeout 10 ros2 topic echo /odom/localization_odom --once
timeout 10 ros2 run tf2_ros tf2_echo map odom
timeout 10 ros2 run tf2_ros tf2_echo odom base_link
timeout 10 ros2 run tf2_ros tf2_echo map base_link
ros2 topic info /tf --verbose
```

通过条件：

- 定位状态进入 `2` 或 `3`，正常运行应稳定为 `3`；
- `/odom/localization_odom` 是 `map` 父帧、`base_link` 子帧；
- TF 只有 `map → odom → base_link` 一条链；
- Vendor 定位节点没有直接广播第二条 `map → base_link`；
- 静止时定位抖动可接受，移动后能回到已测量基准点；
- 重定位时全局修正只反映在 `map → odom`，局部 `odom → base_link` 保持连续；
- 定位输入或状态过期时，`map_odom_corrector` 停止宣告健康。

建议在不少于五个测量点重复定位，记录横向、纵向和航向误差。阶段一目标为已建图
平地路线定位横向误差 P95 小于 `0.20 m`。

## 12. D4：LaserScan、安全链和导航 dry-run

### 12.1 LaserScan

```bash
ros2 launch \
  duojin_l1w_sensor_adapter \
  lidar_to_laserscan.launch.py
```

验证：

```bash
timeout 10 ros2 topic echo /laser_scan --once
timeout 10 ros2 topic hz /laser_scan
ros2 topic info /laser_scan --verbose
```

保持机器人不能运动，在前、后、左右放置已测量距离的测试物，确认：

- 距离和方位与 `base_link` 一致；
- 地面不会形成持续假障碍；
- 低矮障碍能够进入高度切片；
- 机器人自身和线缆不会形成错误停车区；
- 超出 `8.5 m` 的行为符合配置；
- LiDAR TF 缺失时不会继续输出陈旧 scan。

完成这些检查前不得修改参数来“消除告警”。

### 12.2 安全监督器

启动安全节点：

```bash
ros2 launch duojin_l1w_safety safety.launch.py
```

启动后急停必须为激活状态。此阶段不要调用解除命令。

```bash
ros2 topic info /motion/cmd_vel_safe --verbose
timeout 10 ros2 topic echo /motion/cmd_vel_safe --once
timeout 10 ros2 topic echo /diagnostics --once
```

通过条件：

- `/motion/cmd_vel_safe` 只有安全监督器一个发布者；
- 无命令、无定位、数据过期或软件急停激活时持续输出零速；
- `/laser_scan`、`/state/imu`、`/state/odom` 和 `/localization_info`
  均在配置的新鲜度内时才可能允许非零命令；
- 安全节点重启后自动恢复到急停状态；
- NaN/Inf 命令被拒绝。

### 12.3 导航 dry-run

保持软件急停激活：

```bash
export L1W_ACTIVE_BUNDLE="$(
  readlink -f /home/jszr/l1w-maps/default/current
)"
export L1W_ACTIVE_MAP="${L1W_ACTIVE_BUNDLE}/navigation/map.yaml"

ros2 launch \
  duojin_l1w_navigation \
  navigation.launch.py \
  map:="${L1W_ACTIVE_MAP}"
```

检查：

```bash
pgrep -af 'vel_cmd_udp_pub|l1w_robot_agent|safety_supervisor'
ros2 topic info /cmd_vel/nav --verbose
ros2 topic info /motion/cmd_vel_safe --verbose
timeout 10 ros2 run tf2_ros tf2_echo map base_link
```

发送一个位于已知自由区域内的短距离目标。导航器可以在 `/cmd_vel/nav` 产生规划
命令，但软件急停激活时 `/motion/cmd_vel_safe` 必须保持零。若机器人出现任何
运动，测试立即失败并触发物理急停。

D4 通过条件：

- 地图加载成功；
- 全局和局部 costmap 正常；
- MPPI 使用 `Omni`，里程计为 `/state/odom`，`use_sim_time=false`；
- 不存在 `vel_cmd_udp_pub`；
- 软件急停保持时机器人绝不运动；
- 停止规划器后 Robot Agent 的 250 ms 租约能归零。

## 13. D5：受控低速实机运动

D5 必须单独审批。建议首次测试把 Robot Agent 的最终限幅降低到：

```yaml
maximum_forward_speed: 0.15
maximum_lateral_speed: 0.10
maximum_yaw_rate: 0.20
```

修改测试参数后重新构建或通过单独的已审核参数文件启动，不能临时在终端输入一组
无法追溯的参数。

解除软件急停前再次确认：

```bash
pgrep -af 'vel_cmd_udp_pub|l1w_robot_agent|safety_supervisor'
ros2 topic info /motion/cmd_vel_safe --verbose
timeout 5 ros2 topic echo /localization_info --once
timeout 5 ros2 topic echo /laser_scan --once
timeout 5 ros2 topic echo /state/odom --once
```

现场监护人确认后，才执行：

```bash
ros2 service call \
  /safety/set_emergency_stop \
  std_srvs/srv/SetBool \
  '{data: false}'
```

测试顺序：

1. 原地零命令观察 10 秒；
2. 前进 `0.10–0.20 m`；
3. 停车并测量制动距离；
4. 小角度转向；
5. 侧移；
6. 短距离导航目标；
7. 前方减速区测试；
8. 前方停车区测试；
9. 定位停止、scan 停止和规划器停止的故障注入；
10. 网络断开与 Robot Agent 租约测试。

每个动作之间重新确认零速。发生异常或完成测试后立即重新激活软件急停：

```bash
ros2 service call \
  /safety/set_emergency_stop \
  std_srvs/srv/SetBool \
  '{data: true}'
```

然后确认：

```bash
timeout 5 ros2 topic echo /motion/cmd_vel_safe --once
```

输出所有速度分量必须为零。

D5 阶段一建议验收下限：

- 连续运行 2 小时无控制节点崩溃和 TF 断链；
- 命令端到端 P99 延迟小于 `100 ms`；
- LiDAR 到安全监控 P99 年龄小于 `250 ms`；
- 定位横向误差 P95 小于 `0.20 m`；
- 停车位置误差 P95 小于 `0.30 m`；
- 100 次命令源切换没有非预期运动；
- 所有故障注入都满足实测安全制动距离；
- 物理急停和软件急停均通过独立测试。

## 14. Console 测试部署

桌面构建运行镜像：

```bash
docker build -t duojin-l1w-console .
```

首次运行会将默认配置复制到：

```text
${XDG_CONFIG_HOME:-${HOME}/.config}/duojin-l1w/l1w-console.ini
```

核对配置：

```ini
[network]
localIp=192.168.20.169
localPort=43988
robotIp=192.168.20.201

[slam]
remoteHost=192.168.20.202
remoteUser=jszr
remoteWorkspace=/home/jszr/zsibot_roamerx_lite
mapBundleRoot=/home/jszr/l1w-maps
mapSite=default
rmwImplementation=rmw_zenoh_cpp
rosDomainId=24
zenohEndpoint=tcp/192.168.20.202:7447
```

准备免密 SSH：

```bash
ssh-copy-id jszr@192.168.20.202
ssh -o BatchMode=yes jszr@192.168.20.202 true
```

运行：

```bash
scripts/run_l1w_console_docker.sh
```

Console 验证顺序：

1. 只检查 SSH、Zenoh、点云、定位和地图显示；
2. 执行“一键准备 SDK 链路”；
3. 先做建图或定位，不直接进入导航；
4. 导航启动后确认页面明确提示软件急停仍保持；
5. 现场命令行确认后才解除软件急停。

重要：NX Robot Agent 工作时，不要在 Console 的机器人控制页面点击“连接机器人”。
该按钮会初始化桌面厂商 SDK，可能与 NX 的状态目标和运动所有权冲突。此限制在
Console 完成 ROS 化遥控重构前一直有效。

## 15. 故障注入矩阵

| 注入故障 | 预期结果 | 最大响应目标 |
|---|---|---:|
| 停止 `/cmd_vel/nav` | Robot Agent 租约输出归零 | `250 ms` |
| 停止 `/laser_scan` | 安全输出归零 | `300 ms` 加调度余量 |
| 停止 `/state/imu` | 安全输出归零 | `100 ms` 加调度余量 |
| 停止 `/state/odom` | 安全输出归零 | `500 ms` 加调度余量 |
| 定位状态变为 LOST/过期 | 安全输出归零 | `500 ms` 加调度余量 |
| 杀死安全节点 | Robot Agent 租约归零 | `250 ms` |
| 杀死规划器 | Robot Agent 租约归零 | `250 ms` |
| Robot Agent SDK 断连 | 拒绝非零命令并报告诊断 | 按 SDK 实测 |
| 修改地图包任一文件 | 校验失败、拒绝定位/导航 | 启动前 |
| 重启安全节点 | 软件急停自动激活 | 启动时 |
| 网络断开 | 底层与 Robot Agent 均进入停车保护 | 按实测看门狗 |

故障注入必须从可恢复的软件故障开始。拔电、硬断网、物理急停和控制器故障测试
应由机器人硬件负责人制定单独方案。

## 16. 测试证据与报告

每轮至少保存：

```text
/home/jszr/l1w-test-results/<run_id>/
├── version.txt
├── network.txt
├── parameters/
├── colcon-test/
├── logs/
├── bags/
├── maps/
├── measurements.csv
└── acceptance.md
```

`version.txt` 应包含：

- Git HEAD 和 dirty 状态；
- NX 架构、Ubuntu、ROS 版本；
- Vendor SDK 和 `robot_forward` 文件哈希；
- ROS Domain 和 RMW；
- 机器人/NX/桌面 IP；
- 使用的 `map_id`；
- Robot Agent、传感器和安全参数哈希。

建议保存：

```bash
sha256sum \
  /home/jszr/zsibot_roamerx_lite/src/duojin_l1w_motion/config/robot_agent.yaml \
  /home/jszr/zsibot_roamerx_lite/src/duojin_l1w_sensor_adapter/config/lidar_to_laserscan.yaml \
  /home/jszr/zsibot_roamerx_lite/src/duojin_l1w_safety/config/safety.yaml
```

测试结论只允许使用：

- `PASS`：全部必测项通过；
- `FAIL`：出现不符合项；
- `BLOCKED`：外部条件不具备，尚未测试；
- `NOT TESTED`：不在本轮范围。

不得把 `BLOCKED` 或 `NOT TESTED` 写成通过。

## 17. 安全停止和软件回退

安全停止顺序：

```bash
timeout 3 ros2 service call \
  /safety/set_emergency_stop \
  std_srvs/srv/SetBool \
  '{data: true}' || true

cd /home/jszr/zsibot_roamerx_lite
bash script/bash/start_navigation.sh stop || true

pkill -INT -f '[r]os2 launch duojin_l1w_navigation navigation.launch.py' || true
pkill -INT -f '[s]afety_supervisor' || true
pkill -INT -f '[r]os2 launch duojin_l1w_localization localization.launch.py' || true
pkill -INT -f '[m]ap_odom_corrector' || true
pkill -INT -f '[r]os2 launch duojin_l1w_slam slam.launch.py' || true
pkill -INT -f '[l]1w_robot_agent' || true
```

确认不存在运动发布者：

```bash
pgrep -af \
  'vel_cmd_udp_pub|l1w_robot_agent|safety_supervisor|navigation.launch.py'
```

源码回退应恢复第 6.1 节保存的版本或重新部署上一个已验证 Git 提交，然后重新
构建。地图回退只使用：

```bash
# 将示例 map-id 替换为上一个已审核版本
ros2 run duojin_l1w_map_manager l1w-map-bundle activate \
  /home/jszr/l1w-maps/default/20260724T120000Z
```

不要删除失败地图，也不要手工改写 `current` 链接；保留失败产物用于追踪原因。

## 18. 最终验收清单

### 软件

- [ ] D0 完整构建通过；
- [ ] NX 自有包测试零失败；
- [ ] Console 无头和图形启动正常；
- [ ] Vendor 与自有包版本已记录；
- [ ] 日志和 rosbag 已归档。

### 接口

- [ ] `/front_lidar`、`/front_lidar/imu` 活跃；
- [ ] `/state/odom`、`/state/imu`、关节和电量活跃；
- [ ] TF 只有 `map → odom → base_link`；
- [ ] `/laser_scan` 已完成方向、高度和距离标定；
- [ ] 定位状态稳定为 `3`；
- [ ] 定位与导航使用同一已审核 `map_id`。

### 命令与安全

- [ ] `l1w_robot_agent` 是唯一 SDK 运动进程；
- [ ] `vel_cmd_udp_pub` 不存在；
- [ ] `/motion/cmd_vel_safe` 只有一个发布者；
- [ ] 安全节点重启默认急停；
- [ ] 命令租约、数据超时和故障注入均归零；
- [ ] 物理急停、软件急停和底层看门狗均通过；
- [ ] 制动距离和倾角阈值已有实测数据。

### 运行域

- [ ] 路线已建图、已勘察、近似平整；
- [ ] 无未覆盖的沟、坑、断崖和向下楼梯；
- [ ] footprint、膨胀区和停车区已实测；
- [ ] 人员和车辆隔离措施到位；
- [ ] 当前能力限制已写入测试报告。

只有所有适用项通过并由测试负责人签字，才允许从“测试部署”升级为“阶段一实机
验收通过”。
