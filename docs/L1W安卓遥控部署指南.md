# L1W 安卓遥控部署指南

本方案只面向 Retroid Pocket 4（非 Pro）：Android 11、`arm64-v8a`、固定横屏
`1334 × 750`。掌机只负责触控、显示状态/地图和视频；厂商 SDK、运动
闭环、指令租约和失联停车全部在机器狗端执行。

## 1. 网络与安全边界

先在 Retroid Pocket 4 的 Android Wi-Fi 设置中连接机器狗发出的热点；掌机和
狗端计算机随后位于同一专用 WLAN。控制协议为
带私有令牌的 TCP 行分隔 JSON，不提供公网级加密，因此不要把端口 `46000`
直接暴露到互联网。

狗端只允许一个已认证的活动会话。新会话接管、TCP 断开、应用切后台、运动
租约过期或 SDK 失联都会触发速度归零。软急停在狗端锁存，必须显式长按解除。

## 2. 启动狗端网关

```bash
cp config/l1w-remote-gateway.env.example config/l1w-remote-gateway.env
```

编辑该文件，设置至少 16 位的随机令牌，并确认：

```text
DUOJIN_REMOTE_TOKEN=替换为私有随机令牌
DUOJIN_SDK_LOCAL_IP=192.168.20.201
DUOJIN_ROBOT_IP=192.168.20.201
DUOJIN_PROGRAM_CATALOG=/项目绝对路径/config/l1w-programs.json
DUOJIN_VALVE_RELAY_ADDRESS=192.168.234.1
DUOJIN_VALVE_RELAY_PORT=46023
DUOJIN_VALVE_RELAY_TOKEN=与RK3588阀门转发服务一致的至少16位令牌
```

只使用手动遥控时可启动精简容器：

```bash
./scripts/run_l1w_remote_gateway_docker.sh
```

网关使用宿主机网络，通过厂商 Linux SDK 与狗通信，并监听 TCP `46000`。

需要在掌机上启停建图/导航时，狗端网关必须继承 ROS 2 环境；构建网关后改用：

```bash
chmod +x scripts/run_l1w_remote_gateway_host.sh
./scripts/run_l1w_remote_gateway_host.sh
```

`config/l1w-programs.json` 是狗端唯一允许启动的白名单。手机只发送功能 ID，
不能发送 shell 命令。默认包含“激光建图”和“自主导航”；请在部署前把导航的
`DUOJIN_NAVIGATION_MAP_BUNDLE` 改为狗上真实的审核地图路径。LiDAR/IMU 的
`robot_forward` 不随网关常驻：建图或导航开始时由任务进程组启动，任务结束、
失败或被停止时一并退出。若检测到外部常驻实例，任务会拒绝启动，避免产生
无法回收的传感器资源所有者。

ESP32 通过 USB 接在 RK3588 时，将
`config/l1w-valve-relay.env.example` 复制到 RK3588 的
`/etc/duojin-l1w-valve-relay.env`，令牌与网关配置保持一致，并安装
`config/systemd/duojin-l1w-valve-relay.service`。服务只接受来自 NX
`192.168.234.234` 的 UDP `46023` 数据，并向稳定的 `/dev/serial/by-id/...`
设备写入单字节 `W` 或 `S`。

D435i 视频桥接由同一宿主机脚本自动启动，默认使用 `1280×720 @ 6 FPS`，并在
`46020` 端口提供 `/color.mjpg`、`/depth.mjpg`、`/infra1.mjpg`、`/infra2.mjpg`
和 `/pointcloud.mjpg`。点云是
二维投影可视化。若使用 ROS 模式，修改环境文件中的 `DUOJIN_*_TOPIC`。
可用下面的地址检查服务：

```bash
curl http://127.0.0.1:46020/health
```

掌机不再直接读取上述 MJPEG 地址。NX 上的
`duojin-l1w-sensor-rtsp.service` 通过 Jetson 硬件编码器按需发布：

```text
rtsp://192.168.234.234:8555/d435-color
rtsp://192.168.234.234:8555/d435-depth
rtsp://192.168.234.234:8555/d435-ir1
rtsp://192.168.234.234:8555/d435-ir2
rtsp://192.168.234.234:8555/d435-pointcloud
rtsp://192.168.234.234:8555/thermal
```

每一路只在存在 RTSP 读者时启动，读者离开后一秒停止。D435 深度流仍是显示用
伪彩画面；导航、测距和建图继续使用 ROS 中的原始 16 位深度数据。

## 3. 构建与安装 APK

推荐使用可复现的容器构建；它会补齐同版本 Qt Multimedia/ShaderTools、缓存
Gradle 依赖、生成持久的本地开发签名并验证 APK：

```bash
./scripts/build_l1w_android_remote_docker.sh
```

可安装产物位于：

```text
build/l1w-android-remote/L1W-Remote-Retroid-Pocket-4.apk
```

需要保留 `build/l1w-android-signing`，否则重新生成密钥后的 APK 不能覆盖安装
旧版本。正式发布时应改用受控的生产签名密钥。

已有本地 Android/Qt 工具链时，也可以使用下面的脚本。

推荐 Qt 6.8、JDK 17、Android SDK 34、NDK `26.1.10909125`：

```bash
export QT_ANDROID_ROOT=/path/to/Qt/6.8.3/android_arm64_v8a
export QT_HOST_ROOT=/path/to/Qt/6.8.3/gcc_64
export ANDROID_SDK_ROOT=/path/to/Android/Sdk
export ANDROID_NDK_ROOT="$ANDROID_SDK_ROOT/ndk/26.1.10909125"
./scripts/build_l1w_android_remote.sh
```

脚本只构建 `arm64-v8a`。安装输出的 APK：

```bash
adb install -r /path/to/duojin_l1w_remote.apk
```

首次打开“设置”，填写狗端网关 IP、端口 `46000`、相同私有令牌，以及普通
相机 RTSP 地址。D435 默认地址是
`rtsp://192.168.234.234:8555/d435-depth`，狗端热点地址不同时一并修改。

## 4. 操作映射

- Retroid 内置左摇杆：前后与横移；内置右摇杆横轴：偏航旋转，右摇杆纵轴不使用。
- 首页左侧三个油门下方是阀门开关；触控点击或同时按下 L1、R1、L2、R2
  均触发同一切换。APP 启动后首次完成网关认证时自动发送 `W`；RK3588
  确认串口写入后阀门图形变为横向贯通的开状态。下一次发送 `S`，图形变为
  竖向截断的关状态，随后交替。控件不显示状态文字；写入失败或确认超时
  不会改变掌机上的阀门图形。
- 可收起高层动作栏：站立、趴下、握手、普通步态、低姿爬行、爬台模式。
  当前每张卡片统一显示由实际 L1W 模型离线渲染的站立姿态占位图，既不代表
  对应动作姿态，也不代表机器人实时姿态反馈；后续取得动作关键帧后逐张替换。
- 软急停常驻在顶栏；急停解除必须长按确认。
- 普通/D435：普通相机可切换到 D435 RGB、深度、红外 1、红外 2 和点云流。
- 建图：仅保留开始、保存、结束，显示实时雷达点、累计地图和轨迹。
- 狗端 Livox 驱动、SLAM 与桥接必须使用相同的 `ROS_DOMAIN_ID` 和
  `RMW_IMPLEMENTATION`。标准 L1W 部署为域 `24` 和 `rmw_zenoh_cpp`；建图或导航
  启动时由 `robot-launch` 开启 `driver-livox`，任务结束后关闭。
- 导航：加载当前审核地图，显示地图/实时扫描/机器人/路径；点击地图选点，
  确认后发送 Nav2 目标；新目标会替换旧目标，也可显式取消。
- 设置：狗端地址、令牌、普通相机 RTSP，以及 D435i 的 RGB、深度、红外和
  点云流地址。

界面中没有虚拟摇杆。Android 原生层直接读取掌机内置实体摇杆，并消费对应
MotionEvent，避免摇杆移动界面焦点。实体按键不分配运动指令。只有“实体摇杆
在线、TCP 已认证、SDK 已连接、遥测新鲜且未急停”同时成立时才允许遥控；
进入遥控页或恢复连接后必须先将摇杆回中。输入心跳超时、页面切换、应用进入
后台或控制连接断开都会立即归零。展开高层动作栏也会立即锁定摇杆，
收起后必须再次回中才会重新启用。

自主导航会独占底层 SDK。启动时狗端先锁存软急停并释放遥控 SDK；导航页还
有独立的安全锁，只有现场确认后长按解锁才允许目标运动。导航退出后网关重新
接管 SDK，软急停仍保持锁存。

“保存地图”会让 SLAM 把 `map.pcd`、`map.pgm`、`map.yaml` 和轨迹写入狗端
`$HOME/.jszr/map`。新地图不会被掌机自动批准为导航地图；完成现场检查后，按
`src/duojin_l1w_map_manager/README.md` 创建、校验、批准并激活不可变地图包，
导航页才会使用该站点的 `current` 地图。这一人工门禁用于避免未检查地图直接
驱动机器狗。

## 5. 上狗前检查

1. 先架空机器狗或置于安全支架，周围清场。
2. 启动网关后连接掌机，确认状态栏显示在线、SDK 在线和实时电量。
3. 不解除急停，确认遥控页识别到实体摇杆；拨动左右摇杆时机器狗不得运动。
4. 解除急停后使用最低速度比例，短促验证三个运动轴。
5. 保持小速度运动并切换页面、切到系统后台，分别确认狗端立即归零。
6. 再保持小速度运动并关闭 APK/断开 Wi-Fi，确认狗端在 500 ms 内归零。
7. 最后再进行落地低速测试。

物理急停和现场监护不能由软件软急停替代。

## 6. 遥测字段排障

如果掌机已连接但顶栏狗端电量显示 `—`，先检查网关发出的 `battery` 字段，
不要改成读取 Android 电池。顶栏电池属于机器狗 SDK 遥测，Wi-Fi 才属于掌机
平台状态。凡是修改遥测协议或 `RobotRuntime`，除了更新 APK，还必须同步更新
NX 上的 `duojin_l1w_remote_gateway`。

NX 是 ARM aarch64，不能部署桌面 x86-64 容器中提取的网关二进制。应在 NX
本机工具链中构建并运行测试，再只重启用户级
`duojin-l1w-remote-gateway.service`。部署后同时确认服务无重启循环、TCP
`46000` 正常监听，并在掌机实机截图中看到 0–100 的狗端电量。
