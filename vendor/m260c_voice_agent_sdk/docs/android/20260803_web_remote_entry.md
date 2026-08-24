# 7447 Web 遥控入口开发记录（2026-08-03）

## 摘要

本次新增第三种遥控入口：同网段公开 HTTP 网页，默认监听 `0.0.0.0:7447`。它与 Android 第一版保持相同布局和功能：工控机 IP 输入、连接/刷新、状态栏、对话模式开关、停止导览、景点导览大按钮、互斥冲突确认。网页和 API 共用同一端口，因此 Windows 端口穿透或局域网访问只需要暴露 `7447`。

CLI 模拟器目前没有核心契约缺失；它已经覆盖 Android 按钮对应的 HTTP 请求、状态机、互斥和 stop-all。它的不足是不能证明真实浏览器/触屏布局、同源网页请求、Windows 到 WSL 端口穿透和移动浏览器行为。7447 Web 入口正是补齐这个验证面。

WSL 代表机器人工控机、Windows 或同网段另一台机器代表遥控端的测试方法可靠，但可靠范围限于软件环境、HTTP 控制面、网络路径和入口 UI 行为；不能替代最终机器狗上的声学、供电、USB 长稳、移动噪声、回声和真实机器狗 API 验收。

## 设计目标

机器狗任务边界保持不变：

- 景点导览：遥控端选择景点，机器人侧播放该景点固定介绍语音。
- 对话模式：遥控端开启/关闭，机器人侧用 M260C 麦克风、Qwen Realtime 和景点/公园知识库 RAG 与人对话。
- 语音识别唤醒入口暂不实现，不作为当前完成条件。

Web 入口只做控制和状态显示：

- 不采集浏览器麦克风。
- 不上传浏览器音频。
- 不播放助手音频。
- 不读取导览 WAV。
- 不绕过后端动作安全和互斥状态机。

## 新增实现

代码：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_web.py`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/index.html`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.css`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.js`
- `voice_agent_ws/scripts/run_voice_control_web.sh`
- `voice_agent_ws/src/m260c_voice_agent/tests/test_voice_control_web.py`

入口：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447 --dry-run
```

浏览器访问：

```text
http://<WSL_OR_ROBOT_IP>:7447/
```

真实播放/对话测试时去掉 `--dry-run`：

```bash
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447
```

## API 共端口

`7447` 服务复用 `voice_control_service.py` 的后端和请求处理逻辑，同时提供静态页面：

```text
GET  /
GET  /app.css
GET  /app.js
GET  /health
GET  /voice/status
GET  /guide/scenes
POST /guide/play
POST /guide/stop
POST /voice/dialogue/start
POST /voice/dialogue/stop
POST /voice/dialogue/toggle
POST /voice/stop
GET  /logs/latest
```

网页默认把当前 origin 作为控制地址；也允许输入 `192.168.x.x`、`host:port` 或完整 `http://...`。裸 IP 默认补成 `http://<ip>:7447`。

## 界面对齐

Web 首屏结构与 Android `MainActivity` 保持同构：

- 第一行：`工控机 IP` 输入框、`连接`、`刷新`。
- 第二块：状态栏，显示 `state`、dry-run/real、base URL、`request_id`、HTTP 错误码。
- 第三行：`对话模式` 开关、`停止导览`。
- 下方：`导览景点 N` 标题和景点按钮列表。

行为对齐：

- `/guide/scenes` 动态渲染景点。
- `audio_ready=false` 且非 dry-run 时禁用景点按钮。
- 点击景点按钮调用 `POST /guide/play {"scene_id":"..."}`。
- 对话开关调用 `POST /voice/dialogue/start {"audio_source":"alsa"}` 与 `POST /voice/dialogue/stop {}`。
- 遇到 `409 dialogue_running` 或 `409 guide_playing` 时弹确认框，确认后带 `force=true` 重试。
- 每 1.5 秒轮询 `/voice/status`，和 Android 当前轮询节奏一致。

## WSL/Windows 测试结论

该测试方法可靠，因为最终工控机部署形态也是 Linux/ROS/Python 后端对外提供 HTTP 控制面；WSL 发行版和依赖环境与目标工控机一致时，可以有效验证：

- 后端服务能否常驻监听 `0.0.0.0`。
- Windows/同网段设备能否访问控制端口。
- 浏览器入口是否能通过真实 HTTP 请求驱动同一状态机。
- Android/API 契约是否避免依赖本地路径、shell 和浏览器外能力。

该测试方法不能证明：

- 真实机器狗移动时的麦克风拾音质量。
- 扬声器回声对 VAD/Qwen 的影响。
- 电源、USB 线材、集线器、震动环境下的长稳。
- 真实机器狗动作 API 的执行回执。
- APK 在 Android 11 真机上的安装、输入法、屏幕尺寸和系统网络策略。

## 本次设备状态

用户已将麦克风插入 Windows 宿主机。本次会话中检查到：

- Windows `usbipd list` 可见 `3-1 2207:0001 ADB Interface, Digital_Array_Mic`。
- Windows `usbipd list` 可见 `2-2 0d8c:0012 USB Audio Device`。
- 直接 attach 后，WSL `lsusb` 可见 `2207:0001 XFM-DP-V0.0.18` 和 `0d8c:0012 C-Media USB Audio Device`。
- WSL 曾通过 `arecord -l` 枚举到 `card 0: XFMDPV0018 [XFM-DP-V0.0.18]`。
- 随后旧准备脚本复查时出现 `/proc/asound/cards` 有卡、`/dev/snd`/`arecord -l` 又不可见的不稳定状态；该现象需要后续硬件验收继续定位，不能据此宣称 live dialogue 已完成。

## 2026-08-03 现场复测记录

Windows 浏览器提交的请求已经进入 WSL 后端日志。`logs/control_service/events.jsonl` 中 2026-08-03 16:17 左右的 `entrance/main_exhibit/closing` 请求均为 `dry_run=true`，因此当时没有声音是预期行为：后端只模拟状态，不启动 `aplay`。

随后执行硬件重新接入：

- 旧准备脚本直接运行时未能 attach，Windows 侧仍显示设备 `Shared`。
- 手动执行当前 `usbipd-win 5.3.0` 语法后成功 attach：
  - `usbipd attach --wsl Ubuntu --busid 3-1`
  - `usbipd attach --wsl Ubuntu --busid 2-2`
- 已修复 `voice_agent_ws/scripts/m260c_usbipd_auto_attach.ps1`：传入 `--distro Ubuntu` 时不再使用旧的 `--distribution` 参数，而是生成 `usbipd attach --wsl Ubuntu --busid ...`。
- 修复后运行：

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --distro Ubuntu --no-record-test --timeout 20
```

结果：

- Windows `usbipd list`：M260C 麦克风 `3-1` 和 USB 声卡 `2-2` 均为 `Attached`。
- WSL `arecord -l`：`card 0: XFMDPV0018 [XFM-DP-V0.0.18]`。
- WSL `aplay -l`：`card 1: Device [USB Audio Device]`。
- 准备脚本成功播放 `/tmp/m260c_playback_probe.wav`。
- 单独录音探针成功打开 `hw:CARD=XFMDPV0018,DEV=0`。

真实 Web 控制面复测：

- 启动 `scripts/run_voice_control_web.sh --host 127.0.0.1 --port 7447`，`GET /health` 返回 `dry_run=false`。
- 通过 `POST /guide/play {"scene_id":"entrance"}` 触发入口导览。
- 控制日志记录 `dry_run=false` 的 `guide_play_started` 和 `guide_play_finished`。
- `guide_play_finished returncode=0`，播放后状态回到 `idle`。

当前已重启对 Windows/同网段开放的真实模式服务：

```bash
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447
```

`GET /health` 当前返回 `dry_run=false`、`state=idle`。Windows 浏览器刷新页面后继续点击景点按钮，应触发真实导览播放。

## 验收建议

dry-run 网页验收：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447 --dry-run
```

在 Windows 浏览器打开：

```text
http://<WSL_IP_OR_WINDOWS_PORTPROXY_IP>:7447/
```

检查：

- 页面能打开。
- 点击连接后出现 `dry-run` 状态。
- 景点按钮来自 `guide_scenes.json`。
- 点击景点后进入 `guide_playing`。
- 停止导览后回到 `idle`。
- 对话模式开关能进入/退出 `dialogue_active`。
- 导览/对话互斥时出现确认框。

非 dry-run 导览验收：

```bash
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447
```

从网页点击每个景点，确认真实扬声器播放正确导览音频，并在 `logs/control_service/events.jsonl` 留下 `dry_run=false` 的 `guide_play_started` 和 `guide_play_finished`。

live dialogue 验收仍需人与 M260C 配合：

1. 从网页打开对话模式。
2. 对 M260C 说两轮受控问题。
3. 关闭对话或等待 bounded 设置结束。
4. 用 `generate_dialogue_http_acceptance_report.sh` 或 session analysis 生成证据。
