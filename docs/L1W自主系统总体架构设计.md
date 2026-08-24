# DuoJin L1W 自主系统总体架构设计

> 状态：目标架构基线（Architecture Baseline）  
> 适用对象：当前 DuoJin L1W 实机、机器人 NX 主机、桌面控制台  
> 首版边界：使用厂商高层四足运动接口，不实现关节级控制，不设计轮足运动模式切换  
> 设计原则：复用已验证硬件与算法资产，重构系统边界、数据契约、安全链和部署方式

## 1. 文档目的

本文将现有 L1W 硬件、厂商 SDK、RoamerX 建图/定位/导航代码和控制台整合为一套可实施的自主系统架构。它不是算法选型清单，而是后续重构必须共同遵守的系统契约，回答以下问题：

- 哪些现有能力继续复用，哪些仅作为过渡适配，哪些需要重写；
- 机器人、NX 与控制台分别运行什么，谁拥有最终运动命令权；
- 状态估计、地图、规划和安全链如何解耦；
- 当前只有 3D LiDAR、IMU、厂商状态和 RTSP 视频时，首版真正能实现什么；
- 后续增加深度相机、GPU 地形图或三维碰撞图时，怎样不推翻首版；
- 每一阶段以什么条件验收，什么情况下必须停车或降级。

本文以仓库当前实现为事实基础。更细的现状耦合见[《主机耦合与系统架构》](./主机耦合与系统架构.md)。
部署和分级验收步骤见[《L1W 测试部署指南》](./L1W测试部署指南.md)。

### 1.1 实现快照（2026-07-25）

| 架构能力 | 仓库状态 | 仍需验收 |
|---|---|---|
| LiDAR/IMU 标准入口 | 已统一 `/front_lidar`、`/front_lidar/imu`，并提供 `/laser_scan` 投影 | 实机外参、高度切片、延迟 |
| 地图发布 | 已实现不可变 map bundle、SHA-256、审核和原子激活 | NX 部署和真实地图全流程 |
| 本体连续状态 | `l1w_robot_agent` 已发布 `/state/odom`、`odom → base_link`、IMU、关节和电量 | SDK 坐标轴、漂移、协方差、断连与端口独占 |
| 全局定位 | 自有 launch/config 已统一话题；校正器独占发布 `map → odom` | 实机匹配质量、重定位跳变和长期稳定性 |
| 导航入口 | 自有参数覆盖强制实机时钟、`/state/odom`、Omni MPPI 和保守限速 | Vendor Navigo 在 NX 上的完整启动与路线测试 |
| 软件安全出口 | 首版 supervisor 已检查新鲜度、姿态、定位和 LaserScan 停车区，重启默认急停 | 制动距离、动态包络、遮挡/负障碍和硬急停联调 |
| 控制台编排 | 一键流程已改用上述入口并设置启动门禁 | SSH/NX 真实部署验收 |

因此当前状态是“核心架构代码闭环、离线构建与单元测试通过”，不是“实机自主导航验收完成”。

## 2. 当前 L1W 的事实边界

### 2.1 已有硬件和运行环境

| 对象 | 当前能力 | 设计处理 |
|---|---|---|
| L1W 机器人控制器 | 厂商 `mc_ctrl`、UDP 高层控制、状态回传 | 保留，视为受控执行器，不让自主模块直接依赖协议细节 |
| 机器人 NX | ROS 2 Humble、Zenoh、SLAM/定位/导航运行环境 | 保留为实时自主计算主机，重构其进程管理和接口 |
| 3D LiDAR + IMU | `/front_lidar`、`/front_lidar/imu`，由外部 `robot_forward` 提供 | 首版核心感知输入，必须纳入健康检查和版本管理 |
| 厂商状态估计 | 姿态、IMU、机身位置/速度、关节状态、电量、控制模式 | 作为高频本体状态源；位置存在漂移，只用于 `odom` 连续估计 |
| RTSP 相机 | `rtsp://<robot-ip>:8554/test` | 首版仅用于遥检/人工观察；未完成标定前不进入安全闭环 |
| 桌面控制台 | Qt/QML、SDK 直连、SSH 编排、ROS/Zenoh 可视化 | 保留交互界面，逐步取消直连运控和任意进程管理 |

### 2.2 厂商高层控制接口

当前 SDK 已提供：

- `move(vx, vy, yaw_rate)`：平面全向速度控制；
- `standUp()`、`lieDown()`、`passive()`：站立、趴下和软急停；
- `crawl(vx, vy, yaw_rate)`、`cancelCrawl()`：低姿态匍匐；
- `attitudeControl(...)`：姿态和机身高度速率控制；
- 姿态、加速度、角速度、机身位置/速度、电量、控制模式及各关节位置/速度/力矩反馈。

本架构首版只把 `move`、`standUp`、`lieDown` 和 `passive` 纳入自主系统稳定接口。`crawl` 作为受限能力保留，但不由导航器自动切换；`attitudeControl` 仅允许维护或专用行为调用。关节级接口不进入自主层。

### 2.3 当前系统已知约束

1. 机器人状态接收默认使用 UDP `43988`，控制端为 `43997`。同一主机上 GUI 和自主桥同时绑定状态端口会冲突。
2. 历史导航使用 `/cmd_vel` 和旧 UDP 桥；新入口将其隔离为
   `/cmd_vel/nav → /motion/cmd_vel_safe → l1w_robot_agent`，尚待实机替换验收。
3. 历史定位 PCD 与导航 PGM/YAML 来自不同目录；仓库已加入统一
   map bundle、哈希、审核和原子激活，但尚待 NX 部署与实机验收。
4. Vendor 定位输出仍是 `map` 中的 `base_link` 观测；仓库已增加
   `map_odom_corrector` 与本体状态代理形成严格 TF 分层，尚待实机时序验证。
5. `/front_lidar` 到 `/laser_scan` 的投影节点、参数和启动门禁已纳入仓库；
   LiDAR 外参及高度切片尚待实机标定。
6. 首版仓库自有安全监督器已串入唯一控制出口，并对无数据失效关闭；当前
   LaserScan 停车区是过渡实现，还未达到量产级原始 3D 点云身体包络能力。
7. 当前 2D footprint 为 `0.60 m × 0.30 m`，只是初始近似，未经过实机动态包络标定。
8. 没有确认可用于前下视的深度相机，因此首版不能宣称可靠检测沟、坑、断崖等负障碍。

这些约束决定了首要工作不是替换 SLAM，而是先建立正确的系统边界。

## 3. 总体设计结论

适配当前 L1W 的完整体系定义为：

> **双层状态估计 + 三种地图表达 + 三级任务/路线/局部规划 + 单一高层运动适配 + 独立安全链。**

与参考轮足体系的主要差异是：首版不把滚动、步行、混合、跨越等运动模式放进规划状态。规划器只输出厂商高层接口已经稳定支持的 `vx、vy、yaw_rate`；复杂地形在首版被解释为“降速、禁止进入或人工接管”，而不是自动切换未验证步态。

```text
任务目标 / 巡检任务 / VLN 语义目标
                │
                ▼
        任务编排与恢复行为树
                │
                ▼
      拓扑路线 / 全局二维路径规划
                │
                ▼
        局部走廊与轨迹控制器
                │  /cmd_vel/nav
                ▼
       命令仲裁器（唯一所有权）◀── /cmd_vel/teleop
                │  /cmd_vel/selected
                ▼
       系统安全监督与速度包络
                │  /cmd_vel/guarded
                ▼
       原始传感器碰撞监控器
                │  /cmd_vel/safe
                ▼
       L1W 高层 SDK 适配器
                │  move(vx, vy, yaw_rate)
                ▼
             mc_ctrl

3D LiDAR + IMU ──► LIO / SLAM ───────────────┐
厂商状态/关节 ───► 本体里程计 ───────────────┤
先验 PCD ────────► 全局定位与丢失检测 ───────┤
                                                ▼
                              map → odom → base_link
                                                │
                      ┌─────────────────────────┼──────────────────────┐
                      ▼                         ▼                      ▼
                全局地图包              局部高程/通行图          三维净空图
                + 路线图                （阶段二启用）            （阶段三启用）
```

## 4. 架构原则与强制约束

### 4.1 单一运动命令所有权

NX 上只能有一个进程绑定厂商状态端口并向 `mc_ctrl` 发自主运动命令，即 `l1w_robot_agent`。GUI、Nav2、VLN、恢复行为和测试工具都不得直接调用 SDK 或发送 UDP。

命令优先级固定为：

```text
硬件急停 > 软件急停/失联保护 > 人工遥控 > 恢复行为 > 自主导航 > 无命令
```

切换来源时必须先发零速并等待一个可配置静止窗口；禁止两个来源同时写同一 `/cmd_vel`。所有非零命令具有租约，默认 `250 ms` 内未刷新即连续发送零速。

### 4.2 安全链不依赖规划成功

规划器、代价地图或 SLAM 即使认为前方可通行，最后一层仍必须根据原始最新传感器和机器人状态限速或停车。传感器超时由系统安全监督器检查，不能只依赖 collision monitor 的几何区域判断。

### 4.3 局部连续、全局可修正

严格使用：

```text
map → odom → base_link → sensor frames
```

- `odom → base_link`：由厂商本体状态/后续本体融合估计提供，连续、低延迟、允许漂移；
- `map → odom`：由全局 PCD 定位/回环提供，允许缓慢修正或离散跳变；
- 局部控制、速度反馈和 collision monitor 只依赖 `odom` 与 `base_link`；
- 全局规划和任务坐标使用 `map`；
- 禁止定位器同时发布第二条 `map → base_link` 造成 TF 双父节点。

### 4.4 地图作为不可变发布物

生产地图不能由在线定位器直接修改。建图输出经离线整理、校验和人工确认后发布为一个带唯一 `map_id` 的地图包。PCD、PGM、YAML、路线图和标定信息必须属于同一版本。

### 4.5 硬件适配与自主算法隔离

自主模块只能依赖标准 ROS 2 topic、TF、service 和 action；厂商 SDK 类型、UDP 端口、控制模式 18、机器人 IP 只允许出现在硬件适配包与机器配置中。

### 4.6 未观测不等于自由

对于局部二维图、高程图和未来的三维图，未知区域默认按风险处理。当前没有可靠负障碍传感器时，户外沟坎场景必须降低速度、限定路线或要求人工接管。

## 5. 分层架构

### 5.1 硬件与机器人代理层

核心进程 `l1w_robot_agent` 负责：

- 独占初始化厂商 L1W SDK；
- 接收唯一安全速度 `/motion/cmd_vel_safe`；
- 调用 `move(vx, vy, yaw_rate)`；
- 提供站立、趴下、阻尼等受控 action/service；
- 发布标准化 `Odometry`、`Imu`、`JointState`、`BatteryState` 和控制模式；
- 执行命令租约和速度限幅；加速度/jerk 限幅仍由上游平滑器承担，后续应在代理侧增加最终硬限幅；
- SDK 状态超时后停止接受非零命令；
- 在正常退出时发送零速；是否进入 `passive` 由安全策略决定，不能把普通进程退出等同于倒地。

`robot_forward` 继续复用为首版 LiDAR/IMU 驱动，但应由部署层托管，并在其外部加一个传感器适配边界：统一话题、frame、时间戳监控和诊断。后续替换驱动不影响 SLAM。

### 5.2 状态估计层

#### A. 高频本体估计

首版复用厂商姿态、速度和位置估计，标准化发布：

| 输出 | 推荐频率 | 用途 |
|---|---:|---|
| `/state/odom` | 100 Hz 或 SDK 可稳定达到的最高频率 | `odom → base_link`、局部控制反馈 |
| `/state/imu` | 100–400 Hz | 姿态健康、倾角、未来融合 |
| `/joint_states` | 50–100 Hz | 可视化、诊断、接触/滑移扩展 |
| `/robot/state` | 20–50 Hz | 电量、模式、连接和综合状态 |

厂商 `getPosition()` 只能作为局部漂移里程计，不能直接当 `map` 坐标。首版先实测静止漂移、速度噪声、断连行为和坐标轴方向，再设协方差。未经测量不得填全零协方差。

阶段二可增加 contact-aided EKF 或 `robot_localization` 融合关节、接触和 LIO 增量，但接口保持不变。轮速/足端状态如果无法从 SDK可靠获得，不得伪造接触约束。

#### B. 外部世界估计

在线链路拆为三个职责：

1. **局部 LIO**：复用当前 LiDAR-IMU SLAM 前端，提供连续 LiDAR 里程计和建图数据；
2. **先验图定位**：复用 NDT/GICP 定位节点，加载固化 PCD，输出 `map` 中观测位姿、匹配分数和收敛状态；
3. **全局校正器**：根据 `map → base_link` 观测与同时刻 `odom → base_link`，计算并发布唯一 `map → odom`。

定位健康不能只用一个布尔收敛值，应至少组合：匹配误差、内点比例、位姿跳变量、连续失败计数、输入点数和数据年龄。状态定义为：

```text
INITIALIZING → TRACKING → DEGRADED → LOST → RELOCALIZING → TRACKING
```

`DEGRADED` 时降速并禁止进入未知区域；`LOST` 时禁止自主非零运动，只允许受限人工遥控或原地重定位。重定位导致的全局跳变只更新 `map → odom`。

### 5.3 地图层：三种表达并行

三种地图不是同一份数据的临时格式转换，而是服务不同决策的长期表达。

#### 地图 A：全局地图包和路线图

首版必须实现。每个地图包结构建议为：

```text
maps/<site>/<map_id>/
├── manifest.yaml
├── localization/map.pcd
├── navigation/map.yaml
├── navigation/map.pgm
├── routes/route_graph.geojson       # 首版可为空，阶段二启用
├── calibration/sensors.yaml
├── keepouts/keepout_zones.geojson
└── preview/map.png
```

`manifest.yaml` 至少包含：

- `schema_version`、`map_id`、地点、创建时间和坐标系；
- PCD/PGM/YAML/路线图文件的 SHA-256；
- 建图软件与参数版本；
- LiDAR-IMU 外参和时间同步版本；
- 地图分辨率、有效高度范围、覆盖范围；
- 审核状态和兼容的机器人型号。

启动定位/导航时只传 `map_bundle` 路径或 `map_id`，不得分别配置 PCD 与 YAML。地图管理器先校验 manifest、文件存在性和哈希，再原子切换整包。

路线图用于大型厂区、固定巡检和可靠返航。边属性预留：最大速度、净宽、坡度、风险、单/双向、禁行时段、历史成功率和允许能力。由于首版不管理轮足模式，边属性不包含自动步态切换，只表达 `normal/cautious/blocked`。

#### 地图 B：局部 2.5D 高程和通行图

它是复杂地形能力的主要扩展点，但不是首版启动阻塞项。首版仍用 2D rolling costmap，明确仅适用于近似平整、已经勘察的区域。

阶段二在 NX GPU 和传感器实测通过后引入滚动高程图，建议范围 `12–16 m`、分辨率 `0.05 m`，至少包含：

```text
elevation, variance, slope, roughness, step_height,
negative_obstacle, traversability, observation_age, unknown_risk
```

首版不加入语义类别，避免未经验证的视觉分类成为安全判据。高程图首先作为限速和禁行层，而不是直接驱动自动跨越。

#### 地图 C：局部三维身体净空图

阶段三引入 TSDF/ESDF，用于机身、顶部和侧面净空，而非脚下地形。规划器查询 `distance_to_obstacle(x,y,z)`，检查完整机身包络。

当前单个 3D LiDAR 可以为首版软件碰撞监控提供点云，但受遮挡、近场盲区和地面视角限制，不能等价于完整 ESDF。若要可靠启用负障碍和全身三维碰撞，建议增加前下视深度相机或辅助倾斜 LiDAR，并完成硬件同步、内外参和防护设计。

### 5.4 规划与任务层

#### 一级：任务编排

使用行为树或等价状态机组织：目标队列、巡检动作、等待、返航、重定位、清图、人工接管和失败退出。任务层调用标准 action，不直接发布速度。

VLN 只允许输出语义目标、候选 waypoint 或任务约束，必须经过地图验证和导航 action；禁止大模型或视觉语言模块直接发布 `/cmd_vel`。

#### 二级：路线和全局路径

- 小范围首版：基于同一地图包的二维 A*/NavFn 全局路径；
- 固定厂区阶段二：Route Graph 先选可靠路线，再在局部自由空间连接；
- Keepout、单行、速度区和人工审核路径作为显式地图资产；
- 路线失败后可以换边或返回安全点，不能无限原地重规划。

#### 三级：局部轨迹控制

当前 L1W 的 `move(vx,vy,yaw_rate)` 支持侧向速度，因此 MPPI 运动模型应使用 `Omni`，而不是现配置中的 `DiffDrive`。首版在平地和低速条件下使用二维局部代价地图，并以保守参数起步：

| 参数 | 初始工程值 | 说明 |
|---|---:|---|
| 控制频率 | 20 Hz | 不高于稳定里程计频率 |
| 最大前进速度 | 0.6 m/s | 实机标定后再放宽 |
| 最大后退速度 | 0.25 m/s | 后向感知较弱 |
| 最大侧移速度 | 0.25 m/s | 需验证厂商状态机和稳定性 |
| 最大角速度 | 0.6 rad/s | 降低点云运动畸变和侧翻风险 |
| 预测时域 | 2.0–3.0 s | 与 8–12 m 局部感知范围匹配 |
| footprint | 实测后确定 | 初始可沿用 0.60 × 0.30 m，但不得直接作为量产值 |

阶段二把坡度、粗糙度、台阶、未知区、定位置信度和滑移风险加入 critic。地形层只决定轨迹代价和速度包络，不自动要求机器人执行不存在的跨越能力。

### 5.5 安全层

安全分三层，互相独立：

#### S0：机器人控制器硬安全

由机器人 MCU/`mc_ctrl` 负责物理急停、通信看门狗、电机过流、驱动故障和厂商姿态保护。ROS 2 不能替代这一层。需要向厂商确认：命令超时后的实际行为、`passive` 的机械后果、倾覆保护阈值和硬急停回路。

#### S1：系统安全监督器

订阅机器人状态、LiDAR/IMU 时间戳、定位健康、TF、命令源和电量，计算状态：

| 等级 | 系统行为 | 典型触发 |
|---|---|---|
| `NORMAL` | 正常速度包络 | 全部数据新鲜且定位健康 |
| `CAUTIOUS` | 速度缩放至 20–50%，扩大距离 | 定位退化、地图较旧、低电量、轻度打滑 |
| `RECOVERY` | 自主速度归零，只允许运行受控恢复 | 定位丢失、局部图过期、任务异常 |
| `EMERGENCY` | 零速并请求底层保护/人工复位 | 软件急停、严重倾角、SDK 失联、关键故障 |

建议首版阈值以参数形式配置并通过实测标定：

- 速度命令租约：`250 ms`；
- LiDAR 新鲜度：`≤ 300 ms`；
- IMU 新鲜度：`≤ 100 ms`；
- 定位更新：`≤ 500 ms`；
- TF 年龄：`≤ 200 ms`；
- 倾角谨慎阈值：`15°`，停车阈值：`25°`（仅初始值，必须实测）；
- 电量谨慎：`20%`，强制返航/停车：按任务最远距离和电池压降标定。

安全监督器必须“失效关闭”：关键状态没有收到、时间倒退、出现 NaN/Inf 或节点重启时，默认不允许非零自主运动。

#### S2：原始传感器碰撞监控

直接消费 `/front_lidar` 或明确生成的安全点云，绕过 SLAM 和 costmap。至少设置前向停车区、前/侧向减速区和基于预测时间的 approach 区。输出必须串到 SDK 适配器之前。

需要单独修正现有 collision monitor 的两个工程问题：

1. 观测源完全没有数据时，其几何逻辑可能仍透传命令，因此必须由 S1 的 freshness gate 补齐；
2. 点云高度裁剪必须基于实机 `base_link` 和 LiDAR 外参标定，不能照搬示例中的 `0.1–0.5 m`。

## 6. ROS 2 接口契约

下表是目标接口；具体包名可调整，但 topic 语义和唯一发布者规则不应改变。

### 6.1 传感器与状态

| 接口 | 类型 | 唯一发布者 | 说明 |
|---|---|---|---|
| `/sensors/lidar/points` | `sensor_msgs/PointCloud2` | sensor adapter | 由 `/front_lidar` 适配，保留原时间戳 |
| `/sensors/lidar/imu` | `sensor_msgs/Imu` | sensor adapter | 由 `/front_lidar/imu` 适配 |
| `/state/odom` | `nav_msgs/Odometry` | robot agent / estimator | `odom` 中连续本体状态 |
| `/state/imu` | `sensor_msgs/Imu` | robot agent | 厂商机身 IMU；与 LiDAR IMU区分 |
| `/joint_states` | `sensor_msgs/JointState` | robot agent | 关节顺序和名称固定 |
| `/state/localization` | 自定义诊断消息 | localization supervisor | 状态、误差、内点率、年龄 |
| `/state/safety` | 自定义诊断消息 | safety supervisor | 等级、原因、速度比例和是否允许运动 |

### 6.2 命令链

| 接口 | 发布者 → 订阅者 | 规则 |
|---|---|---|
| `/cmd_vel/nav` | local planner → command mux | 自主导航候选命令 |
| `/cmd_vel/teleop` | console/joystick → command mux | 带人工控制租约 |
| `/cmd_vel/recovery` | recovery server → command mux | 仅 RECOVERY 行为期间有效 |
| `/cmd_vel/selected` | command mux → safety supervisor | 唯一选中的候选 |
| `/cmd_vel/guarded` | safety supervisor → collision monitor | 已按系统健康限幅 |
| `/motion/cmd_vel_safe` | collision monitor → robot agent | 唯一可执行速度 |

所有速度均在 `base_link` 语义下表达。禁止遗留节点继续发布根话题 `/cmd_vel`；过渡期使用显式 remap。

### 6.3 行为接口

建议提供：

- `/robot/stand`、`/robot/lie_down`、`/robot/passive`；
- `/navigation/navigate_to_pose`、`/navigation/follow_route`；
- `/mapping/start`、`/mapping/stop_and_save`；
- `/localization/load_map_bundle`、`/localization/relocalize`；
- `/safety/software_estop`、`/safety/reset`。

站立/趴下/阻尼必须检查静止、当前模式和操作者权限。急停复位要求显式人工确认，不能由行为树自动复位。

### 6.4 QoS 与时间

- LiDAR/IMU：`SensorDataQoS`，允许丢帧，不允许积压旧帧；
- 地图、静态配置：`reliable + transient_local`；
- 运动命令：队列深度 1，以最新命令为准；
- 安全状态和诊断：`reliable`；
- 所有主机使用同一时钟源；进入实机前检查 NTP/PTP 偏差；
- 驱动不得用接收时刻无条件覆盖硬件时间戳。

## 7. 进程与部署架构

### 7.1 机器人控制器

只运行厂商固件、`mc_ctrl` 和硬件安全逻辑。它不运行任务、SLAM 或 GUI。控制器网络不可被一般业务节点直接访问；仅 NX 的 robot agent 和必要维护通道可达。

### 7.2 机器人 NX

NX 是自主闭环唯一运行位置，服务划分为：

```text
l1w-hardware.target
  ├── zenoh-router.service
  ├── robot-forward.service
  ├── sensor-adapter.service
  └── l1w-robot-agent.service

l1w-autonomy.target
  ├── state-estimation.service
  ├── localization.service
  ├── map-manager.service
  ├── navigation.service
  ├── collision-monitor.service
  ├── safety-supervisor.service
  └── mission-manager.service
```

使用 systemd 或受控容器管理自动启动、重启策略、日志、资源上限和依赖顺序。关键安全节点异常退出不得被普通 `always restart` 掩盖：其退出首先触发 robot agent 零速，然后再重启。

### 7.3 控制台

控制台只负责：

- 显示状态、地图、视频、诊断和任务进度；
- 调用受控 action/service；
- 发布带租约的遥控命令；
- 发起软件急停。

目标架构中，GUI 不再通过 SSH 拼接命令启动算法，不再占用 SDK `43988`，也不直接向 `43997` 发运动命令。临时保留 SSH 仅用于维护，不属于正常操作流。

### 7.4 网络隔离

至少区分：机器人控制网、NX 内部自主通信、操作员网络。Zenoh 仅暴露必要 ROS 接口，原始高带宽点云按需桥接；SDK UDP 不跨到桌面。所有 IP、端口、ROS domain、Zenoh endpoint 和文件路径集中在一份机器清单中。

## 8. 系统运行模式与状态机

顶层模式定义为：

```text
OFFLINE
  → HARDWARE_READY
  → STANDBY
  ├→ MAPPING
  ├→ LOCALIZING → AUTONOMOUS
  ├→ TELEOP
  └→ MAINTENANCE

任意运行态 → RECOVERY → STANDBY/AUTONOMOUS
任意运行态 → EMERGENCY → 人工复位 → STANDBY
```

强制互斥关系：

- `MAPPING` 与生产地图定位不能同时写同一地图资产；
- `AUTONOMOUS` 与 `TELEOP` 可以热切换，但 command mux 同时只授权一个来源；
- `MAINTENANCE` 下禁止自主导航；
- `EMERGENCY` 下忽略所有非复位行为；
- 地图未加载、定位未健康、安全未放行时不能进入 `AUTONOMOUS`。

## 9. 故障处理和降级矩阵

| 故障 | 检测 | 立即动作 | 恢复条件 |
|---|---|---|---|
| SDK 状态断开 | robot agent 心跳 | 连续零速，禁止新命令 | 状态稳定恢复并人工/策略确认 |
| LiDAR 超时 | S1 freshness | 自主停车 | 连续若干帧有效 |
| IMU 超时/NaN | S1 freshness/合法性 | 停车或紧急 | 数据恢复且姿态可信 |
| 定位退化 | 匹配质量趋势 | 降速、禁止未知区 | 质量持续达标 |
| 定位丢失 | 连续失败/跳变 | 自主停车并重定位 | 重定位通过一致性检查 |
| TF 断链/多发布者 | TF monitor | 自主停车 | TF 唯一且年龄达标 |
| `/laser_scan` 缺失 | topic health | 导航不激活 | 投影节点稳定输出 |
| 地图包不一致 | manifest/hash | 拒绝启动定位/导航 | 完整地图包重新加载 |
| 安全节点退出 | process monitor + agent lease | 命令租约到期归零 | 节点健康且重新授权 |
| 控制台断开 | teleop lease | 遥控归零，自主是否继续按任务策略 | 链路恢复或自主接管 |
| 低电量 | 电量和压降模型 | 降速/返航 | 充电或人工处理 |
| 负障碍不确定 | 路线标注/观测不足 | 禁行或低速人工接管 | 新增传感器并通过验证 |

恢复行为必须有次数、时间和位移上限。重复清图、旋转或后退不得无限循环；超过上限后进入 `RECOVERY` 停止并报告明确原因。

## 10. 现有资产的处理决策

| 现有资产 | 决策 | 说明 |
|---|---|---|
| 厂商 L1W 高层 SDK | 复用并封装 | 唯一落在 robot agent 内，外部只见 ROS 契约 |
| `robot_forward` | 过渡复用 | 记录版本和校验和，补传感器适配与健康检查 |
| 当前 FAST-LIO 类建图 | 复用算法资产 | 重写启动、配置和地图发布流程 |
| 当前 NDT/GICP PCD 定位 | 过渡复用 | 修正话题、传感器名、TF 和健康输出 |
| 当前 Navigo/Nav2 fork | 首版复用 | 统一命名和命令链；后续评估回归上游 Nav2 |
| 当前 MPPI | 复用并重配 | L1W 应使用 `Omni`，重新标定速度/footprint |
| collision monitor | 复用并接入主链 | 增加传感器 freshness gate 和实机区域标定 |
| GUI | 保留 UI，全量重构后端边界 | 移除 SDK 直控和 SSH 正常编排 |
| 现有 PCD/PGM/YAML | 导入新 map bundle | 未能证明同批次的地图不得用于自主验收 |
| 厂商/项目自定义消息 | 适配层内保留 | 核心域建立少量稳定接口，不让 vendor 类型扩散 |
| 轮足模式/RL 步态切换 | 暂缓 | 当前接口和实机能力没有完成验证 |
| 语义/VLN 直接控制 | 禁止 | 只能生成任务目标，不进入速度闭环 |

## 11. 目标代码与配置边界

后续实现建议按以下职责组织，而不是按算法来源堆放：

```text
src/
├── duojin_l1w_interfaces/       # 稳定消息、服务、动作
├── duojin_l1w_hardware/         # SDK、robot_forward、传感器适配
├── duojin_l1w_state_estimation/ # odom、本体融合、TF
├── duojin_l1w_mapping/          # 在线建图与地图导出
├── duojin_l1w_localization/     # PCD 定位、map→odom、重定位
├── duojin_l1w_map_manager/      # map bundle 校验、装载、版本
├── duojin_l1w_perception/       # scan、高程图、ESDF（按阶段启用）
├── duojin_l1w_navigation/       # 全局/局部规划、路线、恢复
├── duojin_l1w_safety/           # mux、supervisor、collision monitor
├── duojin_l1w_mission/          # BT、巡检、返航、VLN 目标适配
├── duojin_l1w_bringup/          # 组合 launch，不包含业务实现
└── duojin_l1w_control_gui/      # 只依赖稳定远程接口
```

`vendor/` 保持只读上游快照。需要修复的 vendor 代码应通过补丁记录或迁入自有包，避免长期直接修改且无法追踪来源。

配置分为三层：

```text
config/common/                  # 所有 L1W 通用默认值
config/robots/<robot_id>.yaml   # IP、外参、footprint、限速、端口
maps/<site>/<map_id>/           # 地图和路线资产
```

启动时打印最终解析后的配置摘要，但日志不得输出密码、密钥或敏感凭据。

## 12. 分阶段实施路线

### 阶段 0：测量与基线冻结

目标是先证明现状，而不是换算法。

- 记录 SDK/`robot_forward` 二进制版本、哈希和网络配置；
- 测量 SDK 状态频率、延迟、静止漂移、命令超时行为；
- 测量 LiDAR/IMU 频率、时间戳、丢包和外参；
- 实测机器人静态和动态 footprint；
- 建立 rosbag 基准数据与当前地图备份；
- 确认物理急停和 `passive` 的真实行为。

完成标准：所有关键接口都有频率、延迟、坐标和超时报告。

### 阶段 1：安全可用的平地自主闭环

- 建立唯一 robot agent，移除 GUI/旧桥的并发直控；
- 建立 command mux、租约、安全监督、collision monitor 串联；
- 修复 `map → odom → base_link`；
- 把 PointCloud2→LaserScan 纳入正式启动和健康检查；
- 统一 map bundle；
- MPPI 改为 `Omni` 并保守标定；
- 用受控 service/action 替代 GUI SSH 编排。

适用范围：室内/厂区近似平地、已建图、已勘察路线。

### 阶段 2：可靠路线和有限复杂地形

- 引入 Route Graph、keepout 和速度区；
- 加入局部高程图和几何 traversability；
- 把地形首先用于降速/禁行；
- 增加滑移、定位退化和地图年龄 critic；
- 建立自动回放和场景回归测试。

适用范围：缓坡、轻微起伏、经过验证的固定路线。仍不承诺自动跨沟、跨阶。

### 阶段 3：三维净空与负障碍

- 增加前下视深度相机或辅助 LiDAR；
- 完成时间同步、内外参和遮挡分析；
- 引入 TSDF/ESDF 和全身包络碰撞；
- 显式检测下台阶、坑、沟和断崖；
- 通过专用测试场验证后才允许无人进入复杂地形。

### 阶段 4：高级运动能力（可选）

只有厂商或自研底层明确提供可验证的步态/姿态能力后，才考虑把 `crawl`、机身高度或更多运动模式纳入规划状态。学习策略只能输出受限中层意图，并始终经过同一安全链。

## 13. 验收与安全门槛

### 13.1 接口和确定性

- 全系统只有一个厂商 SDK/UDP 命令发送进程；
- `/motion/cmd_vel_safe` 只有一个发布者和一个执行订阅者；
- TF 树始终只有 `map → odom → base_link` 一条链；
- PCD、PGM、YAML 的 `map_id` 和哈希一致；
- 重新启动任意非底层节点不会留下非零旧命令。

### 13.2 故障注入

必须自动或半自动验证：

1. 拔掉 LiDAR 数据，机器人在阈值内停车；
2. 停止定位，先降速后停车，不发生控制跳变；
3. 杀死规划器、安全节点、collision monitor 和 GUI，均不保留旧速度；
4. 制造 TF 断链、时间戳过期和 NaN，安全监督器拒绝运动；
5. 切换遥控/自主时先归零且不存在双发布竞争；
6. 加载不完整或被修改的地图包时拒绝启动；
7. 网络断开后底层看门狗在已确认的时间内停车。

### 13.3 运行性能

阶段 1 建议验收下限：

- 连续运行 2 小时无控制进程崩溃和 TF 断链；
- 速度命令端到端 P99 延迟小于 `100 ms`；
- LiDAR 到 collision monitor P99 年龄小于 `250 ms`；
- 已建图平地路线定位横向误差 P95 小于 `0.20 m`；
- 任务停车位置误差 P95 小于 `0.30 m`；
- 100 次命令源切换无非预期运动；
- 所有停车故障注入均满足经实机确认的安全制动距离。

这些数值是首版目标，不替代制动、倾覆和地形测试得到的最终安全参数。

## 14. 当前不能承诺的能力

在新增传感器和专项验证前，本体系明确不承诺：

- 对沟、坑、断崖和向下楼梯的全天候可靠检测；
- 无先验路线的高速野外自主；
- 自动步态切换、跨越、爬楼或轮足混合控制；
- 仅凭 RTSP 视频参与硬实时避障；
- 定位丢失时继续全速自主；
- 用学习模型替代独立安全链。

把这些限制写入产品运行域（ODD）比在参数中隐藏风险更重要。

## 15. 最终决策摘要

1. 保留当前 L1W 硬件、厂商高层 SDK、LiDAR/IMU 驱动和已有建图/定位/导航算法资产。
2. 全量重构它们之间的边界：唯一运动代理、标准状态接口、TF 分层、地图包、生命周期和诊断。
3. 首版以安全可靠的平地/固定路线自主为目标，不把轮足模式或自动跨越塞进主链。
4. 完整体系仍保留三地图和三级规划，但高程图、ESDF、负障碍按传感器和验证条件分阶段启用。
5. 最高优先级不是更换 SLAM，而是完成命令唯一所有权、独立安全链、`map → odom → base_link` 和地图一致性。
6. GUI、VLN 和任务层都只能发高层意图，任何模块都不能绕过安全链直达 `mc_ctrl`。

这套架构允许后续替换 SLAM、规划器、深度感知或底层运动策略，而不会再次改动机器人硬件接口、安全责任边界和操作流程。
