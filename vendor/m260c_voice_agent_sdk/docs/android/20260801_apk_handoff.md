# Android APK 交付说明（2026-08-01）

## 摘要

本文说明 debug APK 的打包、交付和手动验收方式。它适用于 Android 遥控端阶段性交付，不改变机器人侧负责音频和智能能力的边界。

## 交付物

APK 交付脚本：

```bash
cd /home/wuzg/ros/android
scripts/package_handoff.sh
```

脚本会重新执行 JVM 合约测试、APK 构建和 APK 元数据验证，然后输出：

```text
android/app/build/handoff/m260c-voice-remote-debug-0.1.0.apk
android/app/build/reports/apk_handoff.txt
```

`apk_handoff.txt` 包含 APK 路径、大小、SHA256、包名、版本、SDK 范围、启动 Activity 和权限信息。`app/build/` 已被 `.gitignore` 排除，不进入版本控制。

## 安装方式

将以下 APK 发送到 Android 遥控器并安装：

```text
/home/wuzg/ros/android/app/build/handoff/m260c-voice-remote-debug-0.1.0.apk
```

当前 APK 是 debug 签名包，适合本阶段 sideload 验收。Android 11 需要允许对应文件管理器、浏览器或传输工具安装未知来源应用。

安装后应用名为：

```text
M260C 语音遥控
```

包名：

```text
com.m260c.voicecontrol
```

## 网络前提

最终部署到机器人工控机时：

- 在工控机运行 `voice_control_service.py`，监听 `0.0.0.0:8765`。
- Android 遥控器和工控机在同一可达网络。
- App 左上角输入工控机 IP，例如 `192.168.1.20`，App 会自动使用 `http://192.168.1.20:8765`。

当前用 WSL 模拟工控机时：

- WSL 内服务仍应监听 `0.0.0.0:8765`。
- Android 遥控器必须能从局域网访问到该端口。
- 如果 WSL2 使用默认 NAT，Android 设备通常不能直接访问 WSL 内部 IP；需要 Windows 侧端口转发/防火墙放行，或启用可让局域网访问 WSL 服务的网络模式。
- 若 Android 无法连接，先用同网段另一台设备访问 `http://<目标IP>:8765/health` 验证，不要把问题归因于 APK。

后端 dry-run 启动命令：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

## 手动验收

1. 打开 `M260C 语音遥控`。
2. 在左上角输入 WSL/工控机 IP，点击 `连接`。
3. 状态栏应显示已连接、`dry-run` 或 `real`、base URL 和 `request_id`。
4. 导览景点区域应出现来自 `/guide/scenes` 的大按钮。
5. 点击任一导览按钮，状态应进入 `guide_playing`。
6. 点击 `停止导览`，状态应回到 `idle`。
7. 打开 `对话模式`，状态应进入 `dialogue_active`。
8. 关闭 `对话模式`，状态应回到 `idle`。
9. 在导览播放时开启对话、或在对话中播放导览，应出现二次确认；确认后才会发送 `force=true`。

## 当前边界

我无法在本机替你完成 Android 遥控器实机安装，因为你不会把遥控器连接给我操作。当前可由我证明的部分是：

- APK 可构建。
- APK 包名、版本、权限、SDK 范围、启动 Activity 和签名可验证。
- 客户端 IP 规范化合约可验证。
- Android 依赖的 WSL/工控机 HTTP dry-run 契约可验证。
- APK handoff 包和 SHA256 可生成。

最终仍需你在 Android 遥控器上确认安装、界面显示、同网段 HTTP 连通和按钮触发效果。
