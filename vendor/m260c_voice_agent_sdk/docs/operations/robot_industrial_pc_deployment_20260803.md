# 机器人工控机部署方案（2026-08-03）

## 摘要

当前项目的主目标是把 M260C 语音模块做成机器狗导览后端：机器人侧负责 M260C 麦克风采集、扬声器播放、Qwen Realtime 对话、本地 RAG、动作安全与日志；遥控机只通过 HTTP 发出“播放景点导览 / 停止导览 / 开启对话模式 / 关闭对话模式 / 查询状态”等控制请求。当前 WSL 环境用于模拟机器人工控机，同网段 Windows 或 Android 用作遥控端。

推荐部署方案是 **SSH + rsync 增量同步**，以 `firefly@192.168.20.201` 作为第一目标，`jszr@192.168.20.202` 作为备选目标。Codex 可以通过 SSH 维持较长开发会话；为了减少密码交互，建议后续配置 SSH key 或至少启用脚本内的 `ControlMaster/ControlPersist` 复用连接。暂不新建 Git 子仓库：当前单一仓库已经同时承载机器人后端、Android 遥控端、历史文档和厂家 SDK 摘要，拆子仓库会增加跨目录文档和验收脚本的维护成本。Git 远端可以作为长期版本源，但机器人上线同步优先使用可控的 rsync 过滤清单。

本轮新增 `voice_agent_ws/scripts/deploy_robot_sync.sh` 作为统一入口，默认 dry-run。它只同步机器人运行和遥控端源码需要的文件，排除凭据、日志、报告、录音、构建产物、Android SDK、本地 Codex 状态和大型厂家资料。`site_content/` 被定义为可部署的景点/RAG 内容资产目录，里面的导览 WAV 会被保留；历史测试录音仍继续忽略。

## 当前任务与边界

机器人实际任务：

- 在特定景点播放特定介绍语音，触发方式来自遥控端。
- 遥控开启或关闭对话模式；对话内容基于景点、公园和项目资料的本地 RAG，并由 Qwen Realtime 完成语音理解与回复。
- 语音识别唤醒路径当前不作为完成条件；当前明确入口是遥控开启对话模式。
- Android/Windows 遥控端是控制/status 客户端，不采集、不上传、不播放音频。

机器人侧必须保留的安全边界：

- 导览播放和对话模式互斥，除非遥控端经过二次确认发送 `force=true`。
- 模型不能直接执行机器狗动作；动作仍必须经过本地 FSM、白名单、参数检查和确认。
- 真实机器狗动作 API 未固定前，默认保持 mock 或 JSONL handoff/command bridge。

## 目录总览

需要部署到工控机：

- `voice_agent_ws/`：核心机器人侧运行工作区。包含 Python/ROS2 包、控制服务、Qwen client、VAD、动作 FSM、验收脚本、配置和内容资产。
- `voice_agent_ws/site_content/`：当前推荐的景点内容资产目录。包含 `guide_scenes.json`、`guide_audio/*.wav` 和 `knowledge/*.md`，必须进入部署包。
- `voice_agent_ws/config/`：模型、音频、动作、视觉和 RAG 配置。现场私有改动应留在工控机本地，必要时再反向整理回仓库。
- `voice_agent_ws/scripts/`：运行、体检、验收和部署脚本。
- `docs/`、`VOICE_AGENT_DEPLOYMENT.md`、`voice_agent_ws/README.md`：工程留痕、现场排障和交接资料。
- `android/`：遥控器源码和 APK 构建脚本。它不在工控机运行，但保留源码有利于同一部署目录内交接接口契约。`android/.sdk*`、`android/app/build/` 不同步。
- `api_key.example`：凭据模板。真实 `api_key` 不同步。

可选部署：

- `m260c_offline_dev/src/` 和 `m260c_offline_dev/scripts/`：只有当工控机仍需要厂家离线 ROS2 SDK、消息包或离线命令词节点时才同步。默认不随机器人后端部署，避免把厂家库、构建产物和历史录音混入常规上线包。

不部署：

- `res/`：厂家原始资料和大文件归档，适合留在开发机。
- `voice_agent_ws/logs/`、`voice_agent_ws/reports/`、`voice_agent_ws/recordings/`：运行证据和实验数据，按需人工打包，不作为代码部署。
- `voice_agent_ws/build/`、`voice_agent_ws/install/`、`voice_agent_ws/log/`、`voice_agent_ws/.cache/`：目标机本地重新生成。
- `m260c_offline_dev/build/`、`m260c_offline_dev/install/`、`m260c_offline_dev/log*/`、`m260c_offline_dev/msc/`、`m260c_offline_dev/recordings/`：构建、缓存、日志和历史样本。
- `android/.sdk/`、`android/.sdk-win/`、`android/.gradle/`、`android/app/build/`、debug keystore、APK 输出：遥控端开发机本地生成。
- `.codex/`、`.agents/`、`.vscode/`、`tmp/`、`logs/`、`api_key`：本机私有或临时状态。

## 推荐 SSH 工作流

首次使用时先手动确认哪台机器是工控机：

```bash
ssh firefly@192.168.20.201
ssh jszr@192.168.20.202
```

密码不要写入仓库或脚本。可以先继续手动输入密码 `1`；稳定开发阶段建议改成 SSH key：

```bash
ssh-keygen -t ed25519 -C m260c-codex
ssh-copy-id firefly@192.168.20.201
```

Codex 侧长会话建议用脚本默认的 SSH control socket。第一次连接输入密码后，后续几小时内 rsync 和 ssh 会复用连接：

```bash
ssh -o ControlMaster=auto -o ControlPersist=4h -S ~/.ssh/m260c-%r@%h:%p firefly@192.168.20.201
```

## 同步命令

先 dry-run：

```bash
cd /home/wuzg/ros
voice_agent_ws/scripts/deploy_robot_sync.sh \
  --target firefly@192.168.20.201 \
  --dest ~/ros/m260c_robot_runtime
```

确认清单后实际上传：

```bash
voice_agent_ws/scripts/deploy_robot_sync.sh \
  --target firefly@192.168.20.201 \
  --dest ~/ros/m260c_robot_runtime \
  --apply
```

如果目标机需要厂家离线 SDK 源码：

```bash
voice_agent_ws/scripts/deploy_robot_sync.sh \
  --target firefly@192.168.20.201 \
  --dest ~/ros/m260c_robot_runtime \
  --with-offline-sdk \
  --apply
```

备选账号/机器：

```bash
voice_agent_ws/scripts/deploy_robot_sync.sh \
  --target jszr@192.168.20.202 \
  --dest ~/ros/m260c_robot_runtime \
  --apply
```

`--delete` 只在确认远端目录由本项目独占时使用。不要把部署目录设成用户 home 或已有 ROS 大工作区根目录。

## 目标机初始化

在工控机上：

```bash
cd ~/ros/m260c_robot_runtime/voice_agent_ws
scripts/install_ubuntu22_ros2.sh
scripts/rebuild_knowledge_index.sh
scripts/validate_voice_agent_offline.sh
```

配置 DashScope 凭据二选一：

```bash
export DASHSCOPE_API_KEY="..."
export DASHSCOPE_REGION="cn-beijing"
```

或在远端部署根目录创建本地私有文件：

```bash
cd ~/ros/m260c_robot_runtime
cp api_key.example api_key
```

然后编辑 `api_key`。该文件被 `.gitignore` 和部署脚本排除。

## 当前 WSL 硬件状态

2026-08-03 已按旧脚本连接 Windows 宿主机上的 M260C 相关 USB 端点：

- Windows usbipd：`3-1 2207:0001 ADB Interface, Digital_Array_Mic` 为 `Attached`。
- Windows usbipd：`2-2 0d8c:0012 USB Audio Device` 为 `Attached`。
- WSL ALSA capture：`hw:CARD=XFMDPV0018,DEV=0`。
- WSL ALSA playback：`plughw:CARD=Device,DEV=0`。
- `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate` 已更新 `voice_agent_ws/config/audio.json`，录制 `/tmp/m260c_wsl_probe.wav` 并播放 `/tmp/m260c_playback_probe.wav`。
- 非沙箱 WSL doctor：`PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m m260c_voice_agent.doctor --workspace voice_agent_ws` 输出 `Summary: ok=12 warn=2 fail=0`。两个 warning 分别是视觉默认关闭、`usbipd` 不在 Linux PATH 中；这不影响当前 ALSA 采集和播放可见性。

这证明当前 WSL 模拟工控机已能看到采集和播放链路。它还不等于 live 对话质量验收；后续仍需在有人对 M260C 说话时运行 controlled speech hardware acceptance 或 HTTP dialogue acceptance。

## 运行入口

机器人侧 HTTP 控制服务：

```bash
cd ~/ros/m260c_robot_runtime/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765
```

遥控机验证：

```bash
curl http://192.168.20.201:8765/health
curl http://192.168.20.201:8765/guide/scenes
curl http://192.168.20.201:8765/voice/status
```

CLI 遥控器模拟：

```bash
scripts/run_voice_control_client.sh --base-url http://192.168.20.201:8765
scripts/run_voice_control_client.sh --base-url http://192.168.20.201:8765 --command play --scene-id entrance
scripts/run_voice_control_client.sh --base-url http://192.168.20.201:8765 --command toggle-dialogue --max-turns 2 --max-seconds 60
```

Android App 输入工控机 IP，例如 `192.168.20.201`。App 应只访问 HTTP API，不直接依赖远端路径或 shell。

## 验收顺序

1. 工控机本地离线验收：

```bash
cd ~/ros/m260c_robot_runtime/voice_agent_ws
scripts/validate_voice_agent_offline.sh
scripts/generate_control_api_contract_acceptance_report.sh
scripts/generate_control_service_acceptance_report.sh --embedded-http
scripts/generate_control_client_acceptance_report.sh
```

2. 同网段控制面验收：

```bash
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

从 Windows/Android 访问 `/health`、`/guide/scenes`、`/voice/status`。

3. 导览播放验收：

```bash
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765
scripts/run_voice_control_client.sh --base-url http://192.168.20.201:8765 --command play --scene-id entrance
scripts/generate_guide_playback_acceptance_report.sh --required-scene entrance
```

4. 对话模式验收：

```bash
scripts/run_voice_control_client.sh --base-url http://192.168.20.201:8765 --command toggle-dialogue --max-turns 2 --max-seconds 60
scripts/generate_dialogue_http_acceptance_report.sh
```

该步骤需要人对着 M260C 说话，并且工控机有 DashScope 网络和凭据。

## Git 远端策略

短期不要求 GitHub 远端才能部署；rsync 更适合当前频繁调试、带运行资产和现场配置的阶段。后续需要多人协作或回滚发布时，再由用户创建 GitHub 远端，采用：

- 仓库仍保持一个顶层 repo。
- `main` 保存可部署源码和文档。
- 工控机可 `git pull` 获取基线版本，但正式运行前仍执行 `scripts/rebuild_knowledge_index.sh` 和本地验收。
- 现场日志、报告、录音不提交；只在需要复盘时压缩回传。

是否拆子仓库的当前结论：暂不拆。`voice_agent_ws`、`docs` 和 `android` 的接口契约强相关，拆分会让一次需求变更跨仓库提交。厂家 SDK 若未来只作为固定依赖，可考虑单独 Git submodule 或外部安装包；当前先用 `--with-offline-sdk` 按需同步源码。
