# DPilot 0.8.3 掌机部署

2026-11-21，已通过 USB 覆盖安装到 Retroid Pocket 4（SN0008636），保留应用数据；设备原版本为 0.8.0。此次只部署掌机，未发送机器狗或机械臂动作。

- 包名：`com.duojin.l1wremote`
- 版本：`0.8.3`，versionCode `120`
- 安装回执：`Success`；设备回读版本一致，首次安装时间仍为 2026-11-07 23:49:28。
- 签名：沿用既有开发密钥，与安装前 APK 的证书 SHA-256 一致。
- APK SHA-256：`1ef1447dd34b972de090dad5094a9c409ad8bf0b81db4ebd61aeac6eec8f4645`；安装后设备上的 base.apk 哈希相同。
- Android arm64 Release 构建和签名验证通过；最终包名、权限、横屏配置核对完成。应用启动成功，实机首页显示 v0.8.3；启动日志没有发现崩溃或 QML 加载错误。

本版包含最近的首页调整，以及机械臂 Home、重力补偿拖动、停止并保持和掌机会话协议。相关逻辑沿用此前 335 项离线验证结果，此次增加 Android 打包、安装与实机启动检查。

首次安装掌机时无法连接 NX `10.10.10.202`（No route to host），掌机也没有可用的 IPv4 网络路由，当时未更新狗端服务。

同日机器狗启动后，已完成 RK SDK、本地 HTTP 和 NX 转发服务的配套部署，文件校验和接口检查通过。当前系统未识别机械臂 USB-CAN 和两路 D405，控制器尚未启动，尚未完成真机动作验证。详见[狗端部署记录](/home/th1rt3en/dev/forge/a1z-handover/docs/dpilot-0.8.3-dog-deployment-20261121.md)。新掌机不会向未声明新协议的旧服务发动作。

产物位于 `build/dpilot-0.8.3-release/`：

- `DPilot-0.8.3.apk`：已签名安装包。
- `DPilot-0.8.3-client-sources.tar.gz`：本版掌机源码、构建脚本和 Dockerfile 快照，不含签名密钥及独立机械臂 SDK 项目。
- `installed-before-0.8.0.apk`：设备原安装包备份，保留供回退分析；回退低版本仍需遵循 Android 安装限制，不自动卸载清除数据。
- `build.log`、`signature.txt`、`previous-signature.txt`、`badging.txt`、`packaged-manifest.txt`、`install.log`、`installed-version.txt`、`launch.log`、`launch-logcat.txt`、`handheld-home.png`、`SHA256SUMS`：构建、安装和启动证据。
