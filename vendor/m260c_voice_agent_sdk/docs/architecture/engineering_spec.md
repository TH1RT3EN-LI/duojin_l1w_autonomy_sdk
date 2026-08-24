# 机器狗语音助手工程规格与当前结论（2026-07-15）

## 摘要

本文是当前语音助手工程规格。它定义机器人侧负责 M260C 音频、Qwen Realtime、RAG、动作安全和日志，遥控侧只负责控制与状态；任何真实机器狗动作接入都必须留在本地 FSM 和 adapter 边界之后。

## 任务目标

本项目的目标不是单次跑通语音 demo，而是形成一个可长期维护的机器狗语音助手软件工程。依据 `docs/archived/session_records/session_user_instructions_20260708_09.md`、`docs/archived/session_records/voice_agent_session_coverage_20260708_09.md`、`docs/archived/legacy_intro/` 和 Git 历史，当前目标可以明确为：

- 机器狗应能通过 M260C 麦克风和配套扬声器进行自然语音对话。
- 语音助手用 Qwen Omni Realtime 完成语音理解、对话和语音回复。
- 本地软件负责音频采集质量、VAD 切段、回放后清缓冲、动作安全、日志、回放测试和故障诊断。
- 真实机器狗动作接口未最终固定前，只允许通过本地动作 FSM 后面的可配置 adapter 交付动作；默认 `mock`，也可切到 `jsonl_handoff` 让外部桥接进程读取确认后的动作。任何真实执行都必须保留本地白名单、参数范围和确认机制。
- 所有实验、结论、脚本、配置、日志格式和排查路径都要留痕，不能只存在于会话回复里。

## Git 历史结论

当前 Git 历史按成果可分为四层：

- `0194e7d Add M260C offline recognition workflow`：建立 M260C 离线识别、录音样本、恢复脚本和早期 docs，为后续判断“高质量录音是什么样”提供了 2026-07-02 基线。
- `1400f20 init commit`：整理 `docs/archived/legacy_intro/`，新增 `voice_agent_ws`，实现 Python/ROS2 轻量 voice agent、Qwen Realtime client、VAD、动作 FSM、知识库、日志和部署说明。
- `2ff95db Stabilize M260C voice agent realtime audio`：修复 live 对话关键问题，包括 Qwen buffer-too-small、播放回灌、空 transcript 门控、Realtime 流尾事件 drain、手动 turn detection、批量录音分析脚本。
- `98af8d8 Document M260C audio experiments`：形成批量录音矩阵、基线校准、音频 profile、供电/USB/IP 排查、用户指令清单和录音批次清单。

本轮新增内容继续沿着第四层推进：补齐工程级体检入口和规格文档，降低“环境是否可跑”只能靠人工经验判断的问题。

## 当前成果

代码侧已经具备：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/audio.py`：ALSA、TCP、WAV 输入，16 kHz mono PCM 归一化，24 kHz PCM 播放。
- `vad.py`：本地能量 VAD，负责指令边界；Qwen 服务端 VAD 在当前配置中关闭。
- `qwen_realtime.py`：DashScope/Qwen Realtime WebSocket 客户端，支持 session.update、音频 append、图片 append、commit、response.create、尾事件 drain，并区分 spoken audio transcript 与 structured text。
- `runner.py`：文本 dry-run、WAV VAD 回放、Qwen WAV 回放、live ALSA/TCP 对话。
- `action_fsm.py`：动作白名单、参数校验、二次确认、超时/取消、`stop` 直执行。
- `action_adapters.py`：动作 adapter 工厂。默认 `mock`，可配置 `jsonl_handoff` 把确认后的动作写入 JSONL，供后续真实机器狗或 ROS bridge 读取。
- `action_handoff.py`：JSONL handoff 查看/消费工具，支持 cursor、pending 列表和模拟 ack result log，用于真实桥接前的集成测试。
- `action_bridge.py`：无 shell 的命令桥接 runner，按 JSON 配置把确认后的 handoff event 传给真实机器人 SDK/API wrapper，并把执行结果写回 result JSONL。
- `session_state.py`：本地短期会话状态，只保留最近几轮用户转写、助手回复、动作状态和错误摘要，注入下一轮 prompt；第一版不做自动长期记忆。
- `image_capture.py`：视觉请求检测和本地快照接口。`vision.json` 默认禁用；可配置静态文件或命令捕获，把图片复制到 session 目录并写入日志。
- live/Qwen WAV 路径已统一使用 `decide_action_for_turn`：用户 transcript 中的本地规则动作、模型文本中的结构化动作意图、以及 pending 动作的确认/取消都会进入同一个 FSM；Realtime 语音模式下不要求模型输出 JSON，结构化动作文本由本地安全层生成和记录，避免把 Markdown/JSON 读出来。
- `logger.py`：每次运行生成 JSONL 和 WAV 留痕。
- `ros_adapter.py`：固定 ROS2 topic 契约 `/voice_agent/action_intent`、`/voice_agent/action_result`、`/voice_agent/include_image_once`。
- `doctor.py`：新增工程体检入口，检查配置、凭据、知识库、日志目录、依赖和 ALSA 可见性。

脚本侧已经具备：

- Windows/WSL USB/IP 挂载：`m260c_usbipd_auto_attach.ps1`、`m260c_windows_admin_attach.cmd`、`m260c_wsl_audio_prepare.sh`。
- 音频质量分析：`analyze_audio_quality.py`、`summarize_audio_experiments.py`。
- 实验矩阵：`m260c_record_experiment_matrix.sh`、`m260c_record_baseline_calibration.sh`。
- 配置切换：`apply_audio_profile.py`。
- 硬件快照：`capture_audio_hardware_snapshot.sh`，包括 ALSA、USB、Windows 电源和 usbipd 状态。
- 离线验收：`validate_voice_agent_offline.sh`，串联单元测试、无硬件 doctor、`stop` dry-run 和历史 WAV VAD 回放。
- 验收报告：`generate_offline_acceptance_report.sh` / `m260c_voice_acceptance` 会执行同类离线检查并把 JSON/Markdown 报告写入 `voice_agent_ws/reports/offline_acceptance/`。
- Handoff 验收报告：`generate_handoff_acceptance_report.sh` / `m260c_voice_handoff_acceptance` 会演练 `stop` 直执行、移动动作确认、JSONL 消费、cursor 推进和模拟 bridge ack。
- 真机 bridge 验收报告：`generate_robot_bridge_acceptance_report.sh` / `m260c_voice_robot_bridge_acceptance` 会验证真实 bridge result JSONL，拒绝 simulated ack，要求成功状态、`bridge_id`、timestamp、handoff line 和 action 匹配。
- 动作 bridge runner：`run_action_bridge.sh` / `m260c_voice_action_bridge` 会消费 `logs/action_handoff/actions.jsonl`，调用 `config/action_bridge.example.json` 同结构的本地真实 SDK/API wrapper 配置，并写入 `logs/action_handoff/results.jsonl`。
- 视觉验收报告：`generate_vision_acceptance_report.sh` / `m260c_voice_vision_acceptance` 会验证视觉请求检测、禁用时 `requested_not_configured`、静态快照复制和 runner `image_status` 日志。
- Qwen 图片输入验收报告：`generate_qwen_image_acceptance_report.sh` / `m260c_voice_qwen_image_acceptance` 会在离线 fake WebSocket 上验证 Qwen Realtime 图片事件构造，包括 `input_image_buffer.append` 事件、audio/image/commit/response 顺序、JPG/JPEG payload 校验和 base64 大小限制；`generate_online_qwen_acceptance_report.sh --image ...` 已能在真实网络/API 下证明 JPG/JPEG 图片进入 Qwen turn。
- 在线 Qwen 回放验收：`generate_online_qwen_acceptance_report.sh` / `m260c_voice_online_acceptance` 会用历史或指定 WAV 调用 `--qwen-wav`，解析生成的 `session.jsonl`，再执行 Qwen session 分析。
- 硬件验收报告：`generate_hardware_acceptance_report.sh` / `m260c_voice_hardware_acceptance` 会保存硬件快照、运行硬件 doctor、录制被动 probe WAV 并调用音频质量分析，报告写入 `voice_agent_ws/reports/hardware_acceptance/`；默认不假设有人说话，只有加 `--require-speech` 的受控样本才把静音/低语音判为语音质量失败。
- 会话分析报告：`analyze_voice_session.sh` / `m260c_voice_session_report` 会读取 live 或历史 `session.jsonl`，统计 turn、transcript、assistant_text、Qwen 事件、音频指标、动作、视觉状态和错误，报告写入 `voice_agent_ws/reports/session_analysis/`。`generate_live_qwen_acceptance_report.sh` / `m260c_voice_live_acceptance` 会启动有 `--max-turns/--max-seconds` 停止条件的 live Qwen 会话，并把 runner 输出的精确 session 路径和分析结果写入 `voice_agent_ws/reports/live_acceptance/`。
- 总目标审计报告：`generate_goal_audit_report.sh` / `m260c_voice_goal_audit` 汇总最新验收报告和人工 gate，Markdown 会展开每个 gate 的关键证据字段；只有所有 completion gate 为 `ok` 才能认为 goal 完成。

文档侧已经具备：

- 初版架构：`docs/architecture/voice_agent_plan.md`。
- 部署说明：`VOICE_AGENT_DEPLOYMENT.md`。
- 调试复盘：`docs/archived/session_records/voice_agent_session_20260708.md`。
- 会话覆盖索引：`docs/archived/session_records/voice_agent_session_coverage_20260708_09.md`。
- 收音实验计划：`docs/audio/m260c_audio_experiment_plan.md`。
- 基线校准：`docs/audio/m260c_baseline_calibration.md`。
- 供电排查：`docs/audio/m260c_power_audio_debug_20260709.md`。
- 用户指令与录音批次清单：`docs/archived/session_records/session_user_instructions_20260708_09.md`、`docs/archived/audio_records/recording_batches_inventory_20260709.md`。
- 需求-证据矩阵：`docs/architecture/completion_gates.md`。

## 技术框架

当前技术选择是“小而美”的本地控制框架：

```text
M260C 麦克风 / Windows bridge / WAV 回放
  -> 16 kHz S16LE mono frame
  -> 本地 VAD 和质量门控
  -> Qwen Omni Realtime WebSocket
  -> 文本与 24 kHz PCM 音频回应
  -> 本地动作意图解析与动作 FSM
  -> mock dog adapter / JSONL handoff / 后续真实机器狗 adapter
  -> JSONL、WAV、硬件快照、实验报告
```

ROS2 不是语音助手本体的强依赖。第一版保持 Python 主程序可独立运行，ROS2 只作为机器狗集成契约和后续真实 adapter 的接入层。这符合当前目标：在明确任务上保持框架小、可测、可替换。

## 明确程度要求

功能性要求：

- 支持 live 麦克风对话、文本 dry-run、WAV 本地回放、WAV 送 Qwen 回放。
- 支持 M260C 麦克风端和配套扬声器端同时 attach；完整对话验收必须包含播放链路。
- 支持知识库检索和固定 policy 注入，但第一版不做自动长期记忆。
- 支持短期上下文：连续对话中下一轮 prompt 必须包含最近几轮摘要，用于保持任务连续性和动作确认语境。
- 支持按需图片入口的本地快照契约和 Qwen Realtime 图片事件构造。当前实现负责检测视觉请求、抓取或复制快照、写入日志；`--qwen-wav --image` 可在同一手动 turn 里发送 JPG/JPEG 图片。离线 Qwen 图片验收证明事件协议，在线 Qwen 验收证明真实网络/API 下图片 turn 可进入会话。
- 支持动作意图识别、确认和 adapter 执行；真实动作只替换或桥接 adapter，不绕过 FSM。
- 支持真机动作桥接骨架：真实机器狗 API 未固定时，用 JSONL handoff 隔离确认后的动作；API 固定后，用 command bridge 调用真实 wrapper 并产出可审计 result JSONL。
- 支持语音二次确认：模型提出动作后，用户下一轮说“确认执行”或“不要执行”必须由本地 FSM 执行或取消，而不是依赖模型再次返回 JSON。

稳定性要求：

- 本地 VAD 拥有 turn 边界，Qwen Realtime 不再使用服务端 VAD 自动切段。
- 低能量、过短、voiced_pct 不足的 turn 不提交给 Qwen，避免 `buffer too small` 和噪声自激。
- Qwen 错误必须写入 JSONL，并尝试重连继续监听。
- Qwen Realtime 重连次数由 `model.json:max_reconnect_attempts` 控制；耗尽后必须把最后一次重连错误写入日志。
- 播放期间采集缓冲要丢弃，播放后要 drain，避免回复被录回下一轮。
- 只有受控说话样本或 live session 仍显示异常低电平时，才进入供电/USB/IP/线材/Hub 排查；默认被动 probe 不能用来推断硬件故障，也不应据此盲调 VAD。
- `generate_hardware_acceptance_report.sh --stimulus-wav ...` 可用已知 WAV 通过外接扬声器播放并同时录音，作为录放闭环诊断；该结果受扬声器/麦克风距离、朝向、播放音量和房间声学影响，只能标为 `stimulus_ok/stimulus_warn/stimulus_fail`，不能替代 live human speech 证据，也不能单独把硬件判死。

可维护性要求：

- 工程配置集中在 `voice_agent_ws/config/`，现场参数用 profile 切换，不直接手改临时值；人工维护的导览文字、导览 WAV 和 RAG Markdown 集中在 `voice_agent_ws/site_content/`，详见 `docs/operations/voice_agent_site_content_20260803.md`。
- 每次实验保存 matrix、manifest、quality、summary、hardware_snapshot。
- 新行为需要补单元测试或离线回放测试。
- Qwen 供应商协议变化时，只应集中修改 `qwen_realtime.py` 和 `model.json`。
- 真实机器狗 API 明确后，只应新增 adapter 或独立 bridge，不改动作安全边界。
- 短期会话摘要必须有轮数和字段长度上限，不能无限增长，也不能替代结构化日志。

## 体检入口

新增体检命令：

```bash
cd ~/ros
PYTHONPATH=voice_agent_ws/src/m260c_voice_agent \
  python3 -m m260c_voice_agent.doctor --workspace voice_agent_ws
```

安装/构建后也可用：

```bash
m260c_voice_doctor --workspace voice_agent_ws
voice_agent_ws/scripts/run_voice_agent.sh --doctor
```

无硬件或 CI 环境可跳过 ALSA：

```bash
PYTHONPATH=voice_agent_ws/src/m260c_voice_agent \
  python3 -m m260c_voice_agent.doctor --workspace voice_agent_ws --skip-hardware
```

体检覆盖：

- 配置文件是否可加载。
- Qwen Realtime 模型配置是否与本地 VAD 管线一致。
- 音频采样格式和 VAD 质量门控是否仍在安全范围。
- 动作白名单是否只允许 `stop` 直执行。
- DashScope 凭据是否存在。
- 知识库和 SQLite 索引是否存在。
- 日志目录是否可写。
- `arecord`、`aplay`、`powershell.exe`、`usbipd` 是否可见。
- ALSA capture/playback 是否能列出配置设备。

## 验收口径

离线最低验收：

```bash
cd ~/ros
voice_agent_ws/scripts/validate_voice_agent_offline.sh
voice_agent_ws/scripts/generate_offline_acceptance_report.sh
voice_agent_ws/scripts/generate_handoff_acceptance_report.sh
voice_agent_ws/scripts/generate_vision_acceptance_report.sh
voice_agent_ws/scripts/generate_qwen_image_acceptance_report.sh
voice_agent_ws/scripts/generate_robot_bridge_acceptance_report.sh
voice_agent_ws/scripts/generate_goal_audit_report.sh
```

在线 Qwen 回放验收（会把选定 WAV 音频和可选图片发送到 DashScope/Qwen Realtime）：

```bash
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh --wav path/to/input.wav --image path/to/frame.jpg
```

Qwen Realtime 图片输入协议按官方文档固定为 WebSocket 事件 `input_image_buffer.append`，字段为 base64 后的 `image`，图片格式要求 JPG/JPEG；同一 turn 中应至少先发送一次音频，再发送图片，再 `input_audio_buffer.commit` 和 `response.create`。单张图片 base64 后最大 256 KB，建议原始图片低于 190 KB。当前 client 会在本地拒绝空图片、非 JPG/JPEG payload 和超过 256 KB base64 限制的图片。WebRTC 路径使用视频帧，不支持该 WebSocket 图片 append 事件。来源：`https://www.alibabacloud.com/help/en/model-studio/realtime`。

接入硬件后验收：

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate --release-windows-audio
PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m m260c_voice_agent.doctor --workspace voice_agent_ws
voice_agent_ws/scripts/generate_hardware_acceptance_report.sh
voice_agent_ws/scripts/m260c_record_baseline_calibration.sh --case room_reference
voice_agent_ws/scripts/summarize_audio_experiments.py voice_agent_ws/recordings/baseline_calibration/RUN_ID
voice_agent_ws/scripts/run_voice_agent.sh --audio-source alsa
voice_agent_ws/scripts/generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60 --min-turns 2
voice_agent_ws/scripts/analyze_voice_session.sh --require-qwen --min-turns 2
```

完整工程验收应满足：

- `generate_goal_audit_report.sh` 输出 `Complete: true`。
- doctor 无 `fail`；硬件已接入时 capture/playback 不应只有 warning。
- 每日基线近场正面安静样本达到 `rms >= 900`、`voiced_pct >= 30%`、`ok_rate >= 0.8`。
- live 对话能连续多轮正确回应，不出现系统性错轮、空回复播放或自激循环。
- live 和 `--qwen-wav` 的 `session.jsonl` 每轮包含音频文件、transcript、assistant_text、音频指标、Qwen 事件类型、`image_file/image_status` 和错误。
- `generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60 --min-turns 2` 对当前麦克风 live 会话生成 `ok` 报告；若手动运行 agent，则 `analyze_voice_session.sh --require-qwen --min-turns 2` 对该 live `session.jsonl` 也必须为 `ok`。
- 第二轮及后续 prompt 应含有本地短期摘要；摘要只来自当前运行，不跨运行自动记忆。
- 动作测试中 `stop` 直执行，移动/姿态动作必须确认，取消/超时不会执行旧动作。
- live 对话和 Qwen WAV 回放路径中，`input_transcript` 的确认、取消、`stop` 也必须被记录为本地动作决策。
- `config/actions.json` 的 adapter 配置必须通过 doctor；未知 adapter 类型必须拒绝。
- 使用 `jsonl_handoff` 时，运行 agent 时用 `--actions-config actions.handoff.example.json` 切换到 handoff overlay；外部桥接进程必须按 cursor 消费确认后的动作，并写回自己的执行结果；本仓库提供 `m260c_voice_handoff` / `python3 -m m260c_voice_agent.action_handoff` 查看 pending 事件。
- 使用 command bridge 时，必须从 `config/action_bridge.example.json` 复制成本地配置，把每个动作替换成真实机器人 SDK/API wrapper；命令通过 argv 数组执行，handoff event JSON 从 stdin 输入，不经过 shell。wrapper 成功时必须在 stdout 输出一行 JSON 执行证据，`mode` 只能是 `real_robot_api`、`physical_robot`、`robot_sdk`、`robot_ros2` 或 `hardware_api`，并带 `receipt_id`、`robot_timestamp`、`api_response`、`robot_state_after` 或 `hardware_observation` 之一。
- `generate_handoff_acceptance_report.sh` 必须证明 `stop` 入队、移动动作确认后才入队、cursor 消费和 simulated ack 均正常。
- `generate_robot_bridge_acceptance_report.sh` 必须证明真实 bridge 执行结果；simulated ack、dry-run/mock 证据和只返回 0 的命令都不能作为 complete 证据。
- `config/vision.json` 必须通过 doctor；视觉禁用时只能记录 `requested_not_configured`，不能让助手声称已经看到图像。
- `generate_vision_acceptance_report.sh` 必须证明视觉请求会进入日志，且 static snapshot 契约可用。
- `generate_qwen_image_acceptance_report.sh` 必须证明本地 Qwen Realtime 图片事件构造正确；完整验收还需要 `generate_online_qwen_acceptance_report.sh --image ...` 在真实网络/API 下证明图片理解。
- 真机接入前后动作安全边界保持不变。

## 仍需继续推进

- 当前最新硬件状态已经重跑：USB/IP 中 M260C 麦克风和 USB 扬声器均为 `Attached`，ALSA capture/playback 可见，probe 可录制，`audio.json` 已更新到当前设备。默认被动 probe 不要求有人说话；顶层明确记录 `link_status=ok`、`speech_quality_status=unverified`，其中低 RMS/无 voiced 只作为质量摘要，不能作为硬件故障或前端故障结论。受控 playback-record stimulus 可以证明录放闭环能录到已知语音源，但因位置/音量/声学敏感，只作为诊断证据。若要验收语音质量，必须在明确有人对着 M260C 说话时运行 `generate_hardware_acceptance_report.sh --require-speech --duration 6`，或用 live session 分析证明真实语音输入可用。
- 在真实机器狗 API 明确后实现 `RealDogAdapter` 或 JSONL/ROS bridge，并保留 mock adapter、handoff overlay、handoff 消费工具和单元测试。
- Realtime 输出必须保持语音和结构化文本分离：语音只说用户该听到的自然句，本地日志中的 `assistant_structured_text` 由 FSM/白名单生成，不能让模型把 Markdown、JSON 或 XML tag 读出来。
- 针对 Qwen Realtime 的在线协议变化，定期核对 `model.json` 的模型名、事件名和音频格式。
- 增加一组离线 Qwen 回放评估：固定 WAV、模型、prompt，统计 transcript 非空率、意图正确率和响应延迟。
