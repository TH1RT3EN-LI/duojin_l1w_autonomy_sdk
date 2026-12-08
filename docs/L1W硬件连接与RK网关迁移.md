# L1W 硬件连接与 RK3588 网关迁移记录

检查日期：2026-11-14。设备的系统时间可能与实际日期不一致。

## 硬件与现有服务

| 部件或服务 | 当前板卡 | 现场证据 |
| --- | --- | --- |
| 厂商底层运动控制 | RK3588 | `robot-launch` 管理的 `motion_control` 启动 `/opt/export/mc/bin/mc_ctrl`。 |
| 掌机遥控网关 | NX | 用户级 `duojin-l1w-remote-gateway.service` 运行 `duojin_l1w_remote_gateway`；SDK 对端为 `192.168.234.1`。 |
| 单目相机 | RK3588 | `/dev/video11` 为 `rkisp_mainpath`；`ffmedia_stream` 通过 `:8554/test` 发布 H.264，已安装 MediaMTX 按需转发到 `:8555/mono`。 |
| Intel RealSense D435i | NX | `lsusb` 可见 `8086:0b3a`，实际处于 USB 2.0 / 480 Mbps；D435 桥和视频转发在 NX 运行。 |
| Livox MID-360 雷达 | NX | `livox_driver_node` 在 NX 运行，驱动绑定 `192.168.123.19`；设备地址 `192.168.123.20` 位于 NX 的 USB 网卡所在网段。该网卡枚举为 QinHeng USB 10/100 LAN。 |
| 热成像 | 未启用 | 热成像服务已禁用；无需把系统中的所有视频节点都当作相机。 |

## RK 迁移前检查

- RK 和 NX 都是 AArch64，RK 使用 Ubuntu 22.04；两端 SDK 动态库 SHA-256 均为 `38bfb8f84d6cdde3a94ceee03507c0366298edc9bff935ed6fb282d881f56084`。
- RK 自带的 SDK 头文件缺少网关使用的 `climb`、`cancelClimb` 声明。本机随项目维护的目标型号头文件与库导出符号、该型号示例一致。RK 构建使用了项目中的头文件和相同哈希的动态库，没有修改 RK 原有 SDK 目录。
- RK 的临时构建位于 `/home/firefly/l1w-gateway-rk-stage-20261114-k3ADUb`。Debug 的五项测试、假控制器测试以及 Debug/Release 隔离会话测试通过；尚未因此证明 RK 与实际运动控制器间的通信已经迁移完成。
- RK `/opt/export/config/sdk_config.yaml` 当前把 SDK 状态发往 NX 的 `192.168.234.234:43988`。迁移到 RK 需要调整状态目标并按厂商管理方式重启运动控制进程；必须确保同一时刻只有一个网关拥有 SDK，并验证真实遥测、软急停和回滚。
- 掌机已安装的 0.5.82 版本把 NX 视频地址与网关地址关联。0.5.83 新增独立 D435 地址并保留已有配置；单目由网关地址提供，D435 由独立地址提供。APK 已构建并签名，USB 调试未授权，尚未安装到掌机。
- 建图任务和它的工作流桥当前运行于 NX，不能只把网关进程复制到 RK 后假定建图仍可用。迁移前应明确保留方案并验证任务关闭、断线和恢复。

以上记录是现场检查和测试结果；具体迁移状态以之后的部署记录为准。

RK 已安装并启用 `duojin-l1w-mono-rtsp.service`，其 `/etc/duojin-l1w-mono-rtsp.yml` 配置与本机 `config/mediamtx/rk-monocular-rtsp.yml` 一致；按需转发 `rtsp://127.0.0.1:8554/test` 至 `rtsp://192.168.234.1:8555/mono`，不重新编码。来自另一台主机的 RTSP 探测结果为 H.264、1920×1080、约 30 帧/秒。
