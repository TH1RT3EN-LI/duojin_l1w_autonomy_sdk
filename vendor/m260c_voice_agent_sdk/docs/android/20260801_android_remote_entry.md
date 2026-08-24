# Android 遥控器入口开发记录（2026-08-01）

## 摘要

本文记录 Android APK 遥控入口的第一阶段开发。结论是 Android 只作为 HTTP 控制与状态客户端，导览播放、对话模式、音频采集、Qwen Realtime 和动作安全全部留在 WSL 或机器人工控机侧。

## 目标

在项目下新增 `android/`，实现一个可直接面向 Android 11 真机验证的机器狗语音遥控入口。第一版功能保持简洁：

- 左上角输入 WSL/工控机 IP，并持久保存。
- 从后端读取导览景点，渲染为大按钮。
- 提供对话模式开关。
- 持续显示后端状态、错误码和请求追踪信息。

## 技术路线

采用无第三方依赖的原生 Android Java：

- `Activity` + 程序化 UI，不引 AndroidX、Compose、Retrofit。
- `HttpURLConnection` 调用同局域网 HTTP API。
- `SharedPreferences` 保存 IP。
- `Handler` 每 1.5 秒轮询 `/voice/status`。
- `org.json` 解析后端响应。
- `AndroidManifest.xml` 声明 `INTERNET`，并允许局域网明文 HTTP。

不在 Android 中实现语音模型、音频采集、播放或动作安全逻辑；这些能力继续由 WSL/工控机上的 `voice_control_service.py` 统一管理。

## 已实现文件

Android 工程：

- `android/settings.gradle`
- `android/build.gradle`
- `android/gradle.properties`
- `android/app/build.gradle`
- `android/app/src/main/AndroidManifest.xml`
- `android/app/src/main/res/drawable/ic_launcher.xml`
- `android/app/src/main/res/xml/network_security_config.xml`
- `android/app/src/main/res/values/*.xml`
- `android/app/src/main/java/com/m260c/voicecontrol/MainActivity.java`
- `android/app/src/main/java/com/m260c/voicecontrol/RemoteEndpoint.java`
- `android/tests/java/com/m260c/voicecontrol/RemoteEndpointTest.java`
- `android/README.md`
- `android/scripts/acceptance_device.sh`
- `android/scripts/build_debug_apk.sh`
- `android/scripts/install_debug_apk.sh`
- `android/scripts/install_debug_apk_windows.ps1`
- `android/scripts/acceptance_non_device.sh`
- `android/scripts/package_handoff.sh`
- `android/scripts/test_jvm_contracts.sh`
- `android/scripts/verify_debug_apk.sh`

关键行为：

- 输入 `192.168.x.x` 会自动规范为 `http://192.168.x.x:8765`；也允许输入带端口的 `host:port` 或完整 URL。
- 只允许 `http`/`https` URL；其他 scheme 视为无效，避免错误拼接。
- 启动后如果已有保存 IP，会自动连接；输入变更会立即保存。
- 真机验收可通过 Activity extra `control_host` 注入 IP；这和手动输入走同一套持久化逻辑。
- `GET /health` 读取 `dry_run`，`GET /guide/scenes` 动态生成导览按钮。
- `audio_ready=false` 时，非 dry-run 禁用按钮；dry-run 仍允许点击，便于当前阶段验收 UI 和后端状态机。
- 点击导览按钮调用 `POST /guide/play {"scene_id":"..."}`。
- `停止导览` 调用 `POST /guide/stop {}`。
- 对话开关调用 `POST /voice/dialogue/start {"audio_source":"alsa"}` 与 `POST /voice/dialogue/stop {}`。
- 遇到 `409 guide_playing` 或 `409 dialogue_running` 时不直接抢占，而是弹出确认后再发送 `force=true`。
- 状态栏显示 `state`、dry-run/real、base URL、`request_id`、HTTP 状态和 `error_code`。

## API 契约

第一版 Android 客户端依赖以下后端 API：

```text
GET  /health
GET  /guide/scenes
GET  /voice/status
POST /guide/play
POST /guide/stop
POST /voice/dialogue/start
POST /voice/dialogue/stop
```

请求示例：

```json
{"scene_id":"entrance"}
```

```json
{"audio_source":"alsa"}
```

互斥规则：

- 对话中播放导览默认应返回 `409 dialogue_running`。
- 导览中开启对话默认应返回 `409 guide_playing`。
- 只有用户确认后才由 Android 发送 `force=true`。

状态枚举按当前后端实现处理：

```text
idle
guide_playing
dialogue_active
error
```

## 模拟器判断

最初 WSL 环境检查结果：

- 有 Java 11。
- 未发现 `gradle`。
- 未发现 `adb`。
- 未发现 Android SDK 命令行工具。
- Windows PATH 中未发现 `studio64.exe`、`gradle.bat`、`adb.exe`。
- 常见 Windows 安装路径未发现 Android Studio、Android SDK、`android-35/android.jar` 或 Android Studio JBR。

本轮没有在 WSL 内引入模拟器。Android 模拟器通常还需要 SDK、系统镜像和硬件加速配置，容易超出本阶段“数百 MB 以内”的约束。

为了能在当前 WSL 中直接产出 APK，本轮补了项目内最小构建工具链：

- Android command line tools for Linux。
- Android SDK Platform 35。
- Android SDK Build-Tools 35.0.0。
- Android SDK Platform-Tools 37.0.1。
- Eclipse Temurin 17 JRE，仅用于运行新版 Android SDK 工具；源码编译仍使用系统 `javac 11`。

下载缓存已清理；保留的 `android/.sdk/` 约 620 MB，不含任何 emulator system image。该目录已写入 `android/.gitignore`，不进入版本控制。

## 本轮已执行检查

已通过：

```bash
xmllint --noout android/app/src/main/AndroidManifest.xml
xmllint --noout android/app/src/main/res/drawable/ic_launcher.xml
xmllint --noout android/app/src/main/res/xml/network_security_config.xml
xmllint --noout android/app/src/main/res/values/strings.xml
xmllint --noout android/app/src/main/res/values/colors.xml
xmllint --noout android/app/src/main/res/values/styles.xml
android/scripts/build_debug_apk.sh
android/scripts/test_jvm_contracts.sh
android/scripts/verify_debug_apk.sh
android/.sdk/build-tools/35.0.0/apksigner verify --verbose android/app/build/outputs/apk/debug/app-debug.apk
android/.sdk/build-tools/35.0.0/aapt dump badging android/app/build/outputs/apk/debug/app-debug.apk
android/.sdk/build-tools/35.0.0/aapt dump permissions android/app/build/outputs/apk/debug/app-debug.apk
android/.sdk/platform-tools/adb version
android/.sdk/platform-tools/adb devices
git diff --check
```

APK 产物：

```text
android/app/build/outputs/apk/debug/app-debug.apk
```

面向 Android 遥控器发送的 handoff 产物：

```text
android/app/build/handoff/m260c-voice-remote-debug-0.1.0.apk
android/app/build/reports/apk_handoff.txt
```

已确认元数据：

- 包名：`com.m260c.voicecontrol`
- 版本：`versionCode=1`, `versionName=0.1.0`
- `minSdkVersion=23`
- `targetSdkVersion=35`
- 权限：`android.permission.INTERNET`
- 启动 Activity：`com.m260c.voicecontrol.MainActivity`
- 签名：debug keystore，v1/v2/v3 verified
- APK 自检报告：`android/app/build/reports/debug_apk_verification.txt`

受环境和验收方式限制未完成：

```bash
android/scripts/install_debug_apk.sh
```

原因一是你不会把 Android 遥控器接给我操作；原因二是当前 WSL ADB 已发现的一台设备 USB 权限不足：

```text
bc0014408212c8d2490    no permissions
```

随后用 Windows ADB 复核该设备。Windows ADB 能看到它并 push APK，但安装失败：

```text
Performing Push Install
/bin/sh: pm: not found
```

设备 shell 也没有 Android `getprop`：

```text
/bin/sh: getprop: not found
Linux (none) 4.9.191 #266 SMP PREEMPT Wed Jul 27 02:12:52 UTC 2022 aarch64 GNU/Linux
```

这说明当前连接的 BUSID `3-1` 不是目标 Android 11 遥控器/手机，而是一个 aarch64 Linux/`Digital_Array_Mic` 相关设备；它不能安装普通 APK。测试后已把该设备重新 attach 回 WSL。

## 验证计划

后端 dry-run：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

网络连通性：

```bash
curl http://<WSL_OR_ROBOT_IP>:8765/health
curl http://<WSL_OR_ROBOT_IP>:8765/guide/scenes
curl http://<WSL_OR_ROBOT_IP>:8765/voice/status
```

Android 真机：

1. 输入 WSL/工控机 IP，点击连接；或在验收脚本中设置 `ANDROID_ACCEPTANCE_HOST` 自动注入。
2. 确认导览按钮来自后端 `site_content/guide_scenes.json`。
3. 点击导览按钮，状态应进入 `guide_playing`。
4. 点击停止导览，状态应回到 `idle`。
5. 打开对话模式，状态应进入 `dialogue_active`。
6. 关闭对话模式，状态应回到 `idle`。
7. 分别验证导览/对话互斥时的 `409` 提示和 `force=true` 二次确认。
8. 输错 IP 或关闭后端，确认状态栏显示连接失败且不会清空 IP。

生成并发送 APK：

```bash
cd /home/wuzg/ros/android
scripts/package_handoff.sh
```

发送到遥控器的文件：

```text
android/app/build/handoff/m260c-voice-remote-debug-0.1.0.apk
```

可选 ADB 安装命令：

```bash
cd /home/wuzg/ros/android
scripts/install_debug_apk.sh
```

带后端连通性和景点渲染断言的自动验收：

```bash
cd /home/wuzg/ros/android
ANDROID_ACCEPTANCE_HOST=192.168.1.20 \
ANDROID_ACCEPTANCE_EXPECT_SCENE=入口 \
scripts/acceptance_device.sh
```

脚本会在安装后启动 App，确认窗口焦点属于 `com.m260c.voicecontrol`，再通过 `uiautomator dump` 检查 IP 输入、状态栏、导览区域、对话开关和停止导览按钮是否出现在真机 UI 层级中。

真实音频验收：

- 放入真实导览 WAV 到 `voice_agent_ws/site_content/guide_audio/`。
- 去掉后端 `--dry-run`。
- 用 Android 点击导览，确认机器狗/外接扬声器播放对应音频。
- 接入 M260C 麦克风后，用 Android 开关触发 live dialogue，并检查后端 session/live acceptance 报告。

## 未完成或未验证

- 尚未在 Android 11 真机安装运行。
- 尚未在真实同网段环境验证 Android 到 WSL 的防火墙和路由。
- 后端 `site_content/guide_audio/*.wav` 仍需替换为真实现场导览音频，非 dry-run 导览播放依赖这些资源。
- 正式演示网络仍缺认证；当前设计只适合受控局域网验收。
