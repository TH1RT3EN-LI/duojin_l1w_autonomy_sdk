# Android 非真机一键验收记录（2026-08-01）

## 摘要

本文记录 Android 侧非真机验收脚本。它把 JVM 契约、debug APK 构建、APK 自检和可选 HTTP dry-run 契约收成一个命令，作为真机前置证据。

## 目的

在真正 Android 11 设备安装验证前，把所有不依赖真机的 Android 侧证据收成一个命令，覆盖：

- 客户端 URL 规范化 JVM 契约。
- debug APK 构建。
- APK 元数据和签名自检。
- WSL/机器人侧 dry-run HTTP 契约。

## 脚本

新增：

```text
android/scripts/acceptance_non_device.sh
```

默认模式：

```bash
android/scripts/acceptance_non_device.sh
```

覆盖：

- `android/scripts/test_jvm_contracts.sh`
- `android/scripts/build_debug_apk.sh`
- `android/scripts/verify_debug_apk.sh`

HTTP 模式：

```bash
android/scripts/acceptance_non_device.sh --with-http --port 18766
```

额外覆盖：

- 临时启动 `voice_agent_ws/scripts/run_voice_control_service.sh --host 127.0.0.1 --port 18766 --dry-run`
- `GET /health`
- `GET /guide/scenes`
- `GET /voice/status`
- `POST /guide/play`
- `POST /voice/dialogue/start`
- `POST /voice/dialogue/stop`
- 导览/对话互斥与 `force=true` 抢占

脚本结束会停止临时 dry-run 服务。

## 本轮执行结果

默认模式通过：

```text
[OK] JVM client contracts
[OK] Build debug APK
[OK] Verify debug APK
[SKIP] dry-run HTTP contract; pass --with-http to enable
```

HTTP 模式通过：

```text
[OK] JVM client contracts
[OK] Build debug APK
[OK] Verify debug APK
[OK] dry-run HTTP contract
```

报告位置：

```text
android/app/build/reports/non_device_acceptance.txt
```

APK 产物：

```text
android/app/build/outputs/apk/debug/app-debug.apk
```

当前大小：

```text
29K
```

## 结论

已证明，在不依赖 Android 真机的范围内，Android APK 工程、客户端输入契约、APK 元数据/签名、以及与 WSL/机器人侧 HTTP dry-run API 的基本交互都能一键验收通过。

仍未证明：

- APK 在真正 Android 11 遥控器/手机上安装成功。
- 真机 UI 布局与操作体验。
- 真机通过 Wi-Fi/同网段访问 WSL/工控机 IP。
- 非 dry-run 下真实导览播放和 live dialogue。
