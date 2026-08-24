# 未提交改动总整理（ba6c4e925188df367f68288906814137df6ff583）

## 摘要

本次整理覆盖当前工作区全部未提交改动，目标是把 M260C 语音模块从“可运行语音助手框架”推进为“机器狗导览遥控后端 + Android/CLI/Web 三入口 + 可部署内容包 + 可验收证据链”。当前工程边界清晰：WSL/机器人工控机负责 M260C 麦克风采集、USB/外接扬声器播放、Qwen Realtime、RAG、VAD、动作安全和日志；Android、CLI 和 7447 Web 入口只发送 HTTP 控制请求并显示状态。

主体提交 commit ID：`ba6c4e925188df367f68288906814137df6ff583`。本文件在主体提交后由占位文件回填并重命名，文件名包含短 commit ID `ba6c4e9`，正文包含完整 commit ID。单个 commit 无法稳定包含自己的最终 hash，因此该回填动作作为提交后的 follow-up 留痕。

## 任务目标

当前设计目标来自用户需求和既有文档：

- 机器狗伴随人类导览。
- 在特定景点由遥控端触发播放特定介绍语音。
- 遥控端可以开启/关闭基于景点和公园资料 RAG 的对话模式。
- 语音识别打开对话模式尚未实现，不作为当前完成条件。
- WSL 用作机器人工控机的软件/网络替身，Windows 或同网段设备用作遥控端替身。

可靠性判断：

- WSL + Windows/同网段遥控机适合验证 HTTP 控制面、端口穿透、入口 UI、后端状态机和软件环境一致性。
- 该方法不能替代最终机器狗上的供电、USB 长稳、移动噪声、回声、真实场地拾音和真实机器狗动作 API 验收。

## 改动分组

### 1. HTTP 控制服务

新增后端控制面：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_service.py`
- `voice_agent_ws/scripts/run_voice_control_service.sh`

核心能力：

- `GET /health`
- `GET /voice/status`
- `GET /guide/scenes`
- `POST /guide/play`
- `POST /guide/stop`
- `POST /voice/dialogue/start`
- `POST /voice/dialogue/stop`
- `POST /voice/dialogue/toggle`
- `POST /voice/stop`
- `GET /logs/latest`

设计要点：

- 基于 Python 标准库 `ThreadingHTTPServer`，不新增 Web 框架依赖。
- 每个响应包含 `request_id` 和 `response_timestamp`。
- 错误响应包含稳定顶层 `error_code`。
- 导览播放和对话模式互斥；需要抢占时由客户端二次确认后发送 `force=true`。
- 非 dry-run 导览播放通过 `aplay` 调用配置的 ALSA 播放设备。
- 非 dry-run 对话通过 `scripts/run_voice_agent.sh --audio-source alsa/tcp` 启动。
- 后台子进程 stdout/stderr 写入 `logs/control_service/*.stdout.log` 和 `*.stderr.log`，避免 PIPE 堵塞。

### 2. Android 遥控器入口

新增原生 Android Java 工程：

- `android/`
- `android/app/src/main/java/com/m260c/voicecontrol/MainActivity.java`
- `android/app/src/main/java/com/m260c/voicecontrol/RemoteEndpoint.java`
- `android/tests/java/com/m260c/voicecontrol/RemoteEndpointTest.java`

核心行为：

- 顶部输入 WSL/工控机 IP，自动规范为 `http://<host>:8765`。
- 通过 `GET /health`、`GET /guide/scenes`、`GET /voice/status` 获取状态和景点按钮。
- 景点按钮发送 `POST /guide/play`。
- 停止导览发送 `POST /guide/stop`。
- 对话模式开关发送 `POST /voice/dialogue/start` 与 `POST /voice/dialogue/stop`。
- 每 1.5 秒轮询状态。
- 对 `409 guide_playing` 和 `409 dialogue_running` 弹确认后才发送 `force=true`。

Android 工程刻意不引入 AndroidX、Compose、Retrofit 或本地语音依赖。它是薄 HTTP 客户端，不采集、不上传、不播放音频。

### 3. CLI Android 模拟入口

新增：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_client.py`
- `voice_agent_ws/scripts/run_voice_control_client.sh`

用途：

- 在没有 Android 真机时，用同一 HTTP API 模拟 Android 按钮。
- 交互模式提供景点键、对话模式开关、停止导览、全部停止、日志和状态栏。
- 非交互模式支持 `health/status/scenes/play/stop-guide/start-dialogue/stop-dialogue/toggle-dialogue/stop-all/logs`。

结论：

- CLI 模拟器对 HTTP 契约、状态机、互斥冲突和按钮级功能已足够。
- 它不能验证浏览器/触屏布局、Windows 到 WSL 端口穿透或 Android 真机渲染，因此需要 7447 Web 和 APK 真机验收补充。

### 4. 7447 Web 遥控入口

新增：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_web.py`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/index.html`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.css`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.js`
- `voice_agent_ws/scripts/run_voice_control_web.sh`

能力：

- 默认监听 `0.0.0.0:7447`。
- `/`、`/app.css`、`/app.js` 和 `/health`、`/guide/*`、`/voice/*` 共用同一端口。
- 页面布局与 Android 第一版同构：IP 输入、连接/刷新、状态栏、对话模式开关、停止导览、景点大按钮。
- 浏览器默认以当前 origin 为控制地址；裸 IP 默认补成 `http://<ip>:7447`。
- 每 1.5 秒轮询状态；因此 idle 状态下 `request_id` 也会随轮询变化，这只是最近状态请求 ID，不代表业务动作在执行。

现场复测：

- Windows 浏览器提交的请求已进入 WSL `logs/control_service/events.jsonl`。
- 最初无声的原因是服务处于 `dry_run=true`。
- 切换真实模式后，`POST /guide/play {"scene_id":"entrance"}` 触发真实播放，`guide_play_finished returncode=0`，状态回到 `idle`。

### 5. 现场内容目录

新增并定义为可运营内容包：

- `voice_agent_ws/site_content/README.md`
- `voice_agent_ws/site_content/guide_scenes.json`
- `voice_agent_ws/site_content/guide_audio/README.md`
- `voice_agent_ws/site_content/guide_audio/entrance.wav`
- `voice_agent_ws/site_content/guide_audio/main_exhibit.wav`
- `voice_agent_ws/site_content/guide_audio/closing.wav`
- `voice_agent_ws/site_content/knowledge/m260c_voice_agent.md`

调整：

- `voice_agent_ws/config/knowledge.json` 的 `knowledge_dir` 改为 `site_content/knowledge`。
- 原 `voice_agent_ws/knowledge/m260c_voice_agent.md` 删除，内容迁入 `site_content/knowledge/`。
- `doctor.py` 改为递归统计知识库 Markdown，支持后续子目录组织。
- `.gitignore` 继续忽略普通 WAV/录音，但显式允许 `voice_agent_ws/site_content/**/*.wav` 进入版本控制。

目录边界：

- `site_content/`：导览文字、导览 WAV、RAG Markdown，面向运营维护和机器人部署。
- `config/`：声卡、模型、VAD、动作、策略、视觉等工程参数。

### 6. 验收体系

新增验收模块和脚本：

- `control_api_contract_acceptance.py`
- `control_service_acceptance.py`
- `control_client_acceptance.py`
- `guide_playback_acceptance.py`
- `dialogue_http_acceptance.py`
- `generate_control_api_contract_acceptance_report.sh`
- `generate_control_service_acceptance_report.sh`
- `generate_control_client_acceptance_report.sh`
- `generate_guide_playback_acceptance_report.sh`
- `generate_dialogue_http_acceptance_report.sh`

新增契约文档：

- `docs/test/voice_control_http_api_contract_20260801.json`
- `docs/test/voice_control_http_api_20260801.md`
- `docs/test/voice_control_full_flow_plan_20260801.md`
- `docs/test/voice_control_manual_dialogue_test_20260801.md`
- `docs/test/voice_control_real_hardware_record_20260801.md`
- `docs/test/voice_control_verification_status_20260801.md`
- `docs/test/unit_test_inventory_20260801.md`

`goal_audit.py` 新增 gate：

- `android_api_contract_spec`
- `android_control_service_contract`
- `android_cli_simulator_contract`
- `guide_playback_through_http`
- `dialogue_mode_through_http`

这些 gate 防止把“接口可点”误说成“live 对话完成”。当前仍需 HTTP 启动的 M260C live dialogue ok 报告，才能关闭对话模式主缺口。

### 7. 播放安全

`runner.py` 强化了 assistant audio 播放保护：

- spoken transcript 中出现 Markdown、JSON、XML/action 标记时抑制播放。
- 如果没有干净 spoken transcript，但存在结构化文本和音频，也抑制播放。

相关单测：

- `test_runner_action_flow.py` 增加 Markdown 和“无干净 spoken transcript”场景。

目标是避免模型把 Markdown、JSON 或动作结构化内容朗读出来。

### 8. Windows/WSL USB 接入

修复：

- `voice_agent_ws/scripts/m260c_usbipd_auto_attach.ps1`

修复内容：

- 当前 `usbipd-win 5.3.0` 使用 `usbipd attach --wsl Ubuntu --busid ...`。
- 旧脚本在传 `--distro` 时使用 `--distribution`，当前版本不支持。
- 已改为把发行版名作为 `--wsl` 的可选值。

现场复测：

- `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --distro Ubuntu --no-record-test --timeout 20` 成功。
- Windows `usbipd list` 中 M260C 麦克风 `3-1` 和 USB 声卡 `2-2` 为 `Attached`。
- WSL `/proc/asound/cards` 显示：
  - `0 [XFMDPV0018]`: M260C 麦克风
  - `1 [Device]`: USB Audio Device
- `arecord -l` 和 `aplay -l` 均正常。
- 播放探针成功。

### 9. 部署方案

新增：

- `voice_agent_ws/scripts/deploy_robot_sync.sh`
- `docs/operations/robot_industrial_pc_deployment_20260803.md`

方案：

- 采用 SSH + rsync 从 WSL 开发副本同步到机器人工控机。
- 默认目标 `firefly@192.168.20.201`，备选 `jszr@192.168.20.202`。
- 默认 dry-run；`--apply` 才真实上传。
- 默认排除凭据、日志、报告、录音、构建产物、Android SDK、本地 Codex 状态和厂家大资料。
- `site_content/` 作为可部署导览/RAG 内容资产保留。
- 暂不拆子仓库，避免 Android、后端、docs 和接口契约跨仓库维护。

### 10. 文档入口

更新：

- `VOICE_AGENT_DEPLOYMENT.md`
- `voice_agent_ws/README.md`
- `docs/index.html`
- `docs/architecture/voice_agent_plan.md`
- `docs/architecture/voice_agent_engineering_spec_20260715.md`
- `docs/architecture/voice_module_assessment_20260730.md`
- `docs/android/*`

文档现在覆盖：

- 机器人导览任务边界。
- Android/CLI/Web 三入口定位。
- WSL/Windows 网络预检。
- 7447 Web 入口。
- APK 构建与非真机/真机验收。
- 现场内容目录。
- 工控机部署。
- 当前仍未完成的 live dialogue 和真实机器人动作 API 缺口。

## 已执行验证

本次整理前后已确认：

- Windows 浏览器请求已进入 WSL 控制服务日志。
- `GET /health` 在 7447 真实模式下返回 `dry_run=false`、`state=idle`。
- `POST /guide/play {"scene_id":"entrance"}` 在 7447 真实模式下生成 `guide_play_started dry_run=false` 和 `guide_play_finished returncode=0`。
- `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --distro Ubuntu --no-record-test --timeout 20` 成功接入 M260C 麦克风和 USB 声卡，并成功播放探针。
- `PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests` 通过，当前为 `Ran 115 tests ... OK`。
- `node --check voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.js` 通过。
- `python3 -m py_compile voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_web.py` 通过。
- `git diff --check` 通过。

## 已知未完成项

不能过度声明完成：

- 还没有当前 HTTP 启动的 M260C live dialogue ok 报告。
- 还没有 5-10 分钟 guide/dialogue/stop soak 报告。
- 真实机器狗动作 API/bridge 执行回执仍未证明。
- Android APK 真机安装和 UI 渲染仍需目标 Android 11 遥控器实际验收。
- 当前导览 WAV 是测试语音，不等同于最终正式景点录音。

## 提交计划

主体提交已包含本次整理的所有源码、脚本、Android 工程、现场内容和文档改动。主体提交后已执行：

1. 读取主体提交完整 commit ID：`ba6c4e925188df367f68288906814137df6ff583`。
2. 将本文件重命名为 `docs/20260803_uncommitted_change_review_ba6c4e9.md`。
3. 将本文中的占位符替换为完整 commit ID。
4. 追加一个 follow-up 提交，专门记录主体 commit ID。

这样可以避免“文件内容改变导致同一 commit hash 改变”的递归问题，同时满足文件名和内容包含主体 commit ID 的留痕需求。
