# Android APK 构建验证记录（2026-08-01）

## 摘要

本文记录在没有完整 Android Studio 或模拟器环境时，如何用最小 SDK 工具链构建并验证 APK。它是 Android 侧过程记录，不是当前遥控入口的首读文档。

## 构建工具链

为避免等待完整 Android Studio/模拟器环境，本轮在 `android/.sdk/` 下准备了最小 APK 构建工具链：

- Android command line tools for Linux。
- Android SDK Platform 35。
- Android SDK Build-Tools 35.0.0。
- Android SDK Platform-Tools 37.0.1。
- Eclipse Temurin 17 JRE，用于运行 Android SDK 工具。

清理下载缓存后，`android/.sdk/` 占用约 620 MB。没有安装模拟器或系统镜像。

## 构建命令

```bash
cd /home/wuzg/ros
android/scripts/build_debug_apk.sh
android/scripts/verify_debug_apk.sh
android/scripts/acceptance_non_device.sh
android/scripts/acceptance_non_device.sh --with-http --port 18766
```

结果：

```text
Built /home/wuzg/ros/android/app/build/outputs/apk/debug/app-debug.apk
```

APK 大小：

```text
25K android/app/build/outputs/apk/debug/app-debug.apk
```

## APK 元数据

`aapt dump badging` 关键输出：

```text
package: name='com.m260c.voicecontrol' versionCode='1' versionName='0.1.0'
sdkVersion:'23'
targetSdkVersion:'35'
uses-permission: name='android.permission.INTERNET'
application-label:'M260C 语音遥控'
launchable-activity: name='com.m260c.voicecontrol.MainActivity'
```

签名验证：

```text
Verified using v1 scheme (JAR signing): true
Verified using v2 scheme (APK Signature Scheme v2): true
Verified using v3 scheme (APK Signature Scheme v3): true
Number of signers: 1
```

## ADB 探测

项目内 ADB 可运行：

```text
Android Debug Bridge version 1.0.41
Version 37.0.1-15733141
Installed as /home/wuzg/ros/android/.sdk/platform-tools/adb
```

提升权限后执行 `adb devices`，能看到一台设备，但当前 WSL USB 权限不足：

```text
List of devices attached
bc0014408212c8d2490    no permissions
```

随后检查 `usbipd list`，发现 BUSID `3-1` 为：

```text
3-1    2207:0001  ADB Interface, Digital_Array_Mic    Attached
```

为排除 WSL udev 权限问题，本轮临时将 `3-1` detach 回 Windows，并下载 Windows platform-tools 到 `android/.sdk-win/`。Windows ADB 可以看到设备：

```text
bc0014408212c8d2490    device
```

尝试安装 APK 时，APK 成功 push，但设备 shell 返回：

```text
Performing Push Install
/bin/sh: pm: not found
```

进一步检查：

```text
/bin/sh: getprop: not found
Linux (none) 4.9.191 #266 SMP PREEMPT Wed Jul 27 02:12:52 UTC 2022 aarch64 GNU/Linux
```

结论：当前连接的 `3-1` 不是可安装普通 APK 的 Android 11 用户设备，而是一个提供 ADB shell 的 aarch64 Linux/`Digital_Array_Mic` 相关设备；它没有 Android `pm` 包管理器，也没有 `getprop`。因此本轮不能用它证明 APK 真机安装。

验证后已停止 Windows ADB daemon，并将 `3-1` 重新 attach 回 WSL：

```text
3-1    2207:0001  ADB Interface, Digital_Array_Mic    Attached
```

下一步需要连接真正的 Android 11 遥控器/手机，或在 Windows 侧 Android Studio/ADB 中对真实 Android 11 设备安装同一个 APK。

## 验证结论

已经证明：

- Android 工程源码可被当前最小 SDK 工具链编译。
- debug APK 已生成。
- APK 包名、版本、SDK 范围、`INTERNET` 权限和启动 Activity 符合设计。
- APK 已用 debug keystore 签名并通过 `apksigner verify`。
- `android/scripts/verify_debug_apk.sh` 已将上述检查脚本化，报告输出到 `android/app/build/reports/debug_apk_verification.txt`。
- `android/scripts/acceptance_device.sh` 已补真机安装、启动、前台窗口和 `uiautomator` UI 层级门禁；当前设备在安装前因 `no permissions` 被拒绝，没有执行安装。

尚未证明：

- Android 11 真机实际安装成功。
- 真机 UI 渲染效果。
- 真机通过局域网访问 WSL/工控机 HTTP 服务。
- 点击按钮触发机器狗/WSL 后端实际播放导览或开启对话。
