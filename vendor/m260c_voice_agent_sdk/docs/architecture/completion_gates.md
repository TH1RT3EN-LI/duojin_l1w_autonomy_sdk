# 机器狗语音助手需求-证据矩阵（2026-07-15）

## 摘要

本文把机器狗语音助手目标拆成可验证 gate。它的用途是判断“已有实现”是否已经变成“有证据的完成”，尤其要防止在 live dialogue、真实硬件语音质量或真实机器狗 bridge 仍缺证据时过早收口。

## 目的

本文件把当前 goal 的明确要求拆成可验证条目，并列出当前仓库中的证据、验证命令和剩余缺口。它用于防止把“已有大量实现”误判为“完整目标已完成”。

状态定义：

- **已证明**：当前文件和命令输出能直接证明。
- **部分证明**：离线或局部能力已证明，但缺真实硬件、真实网络或真机环境证明。
- **未证明**：还没有足够证据。

## 顶层需求

| 需求 | 当前状态 | 当前证据 | 验证命令或文件 | 缺口 |
| --- | --- | --- | --- | --- |
| 读取过往任务、Git 历史并总结目标和成果 | 已证明 | 会话指令清单、会话覆盖索引、工程规格文档、Git 历史分层总结 | `docs/archived/session_records/session_user_instructions_20260708_09.md`、`docs/archived/session_records/voice_agent_session_coverage_20260708_09.md`、`docs/architecture/engineering_spec.md`、`git log --oneline` | 后续新会话若继续产生重要决策，需要继续追加覆盖索引 |
| 明确机器狗最终任务和语音助手边界 | 已证明 | 工程规格列出 M260C 麦克风/扬声器、Qwen Realtime、本地 VAD、动作 FSM、adapter 边界 | `docs/architecture/engineering_spec.md` | 真机动作 API 未明确，真实 adapter 仍不能定型 |
| 设计 Qwen Omni Realtime 技术框架 | 已证明 | Qwen Realtime client、模型配置、本地 VAD、手动 turn detection、重连、prompt policy、WebSocket 图片 append 事件、本地 JPG/JPEG 校验，以及当前在线 WAV/图片输入报告 | `qwen_realtime.py`、`runner.py`、`config/model.json`、`config/policies.md`、`voice_agent_ws/reports/online_acceptance/20260715_203707/report.md`、`voice_agent_ws/reports/online_acceptance/20260715_203637/report.md` | live 多轮与真机桥接仍需当前实证 |
| 保持小而美、可维护 | 部分证明 | Python 主链路独立运行；ROS2 只是契约层；配置集中；adapter 可替换；单元测试和报告脚本存在 | `voice_agent_ws/src/m260c_voice_agent/`、`config/`、`scripts/validate_voice_agent_offline.sh` | 真实长期运行维护性需要 live soak test 证明 |
| 所有工作和归纳留痕 | 已证明 | docs、reports、JSONL、WAV、hardware snapshot、实验矩阵 | `docs/`、`voice_agent_ws/reports/`、`voice_agent_ws/logs/voice_agent/` | 后续真实硬件恢复或真机执行还需要继续追加报告 |
| 总目标完成度审计 | 部分证明 | goal audit 已聚合最新 offline/handoff/vision/Qwen image/hardware/online/session/robot bridge 报告，当前 `complete=false`，计数为 `ok=5 warn=2 fail=1 missing=0`；Markdown 的 Gate Details 直接列出每个 gate 的关键证据字段 | `voice_agent_ws/reports/goal_audit/20260715_210401/report.md`、`generate_goal_audit_report.sh` | 需要所有 completion gate 为 `ok` |

## 功能需求

| 功能 | 当前状态 | 当前证据 | 验证命令或文件 | 缺口 |
| --- | --- | --- | --- | --- |
| 文本 dry-run | 已证明 | `停止` dry-run 执行到 mock adapter | `voice_agent_ws/scripts/validate_voice_agent_offline.sh` | 无 |
| WAV 本地 VAD 回放 | 已证明 | 历史 WAV 检出 1 个 speech turn | `voice_agent_ws/reports/offline_acceptance/20260715_210357/report.md`、`validate_voice_agent_offline.sh` | 无 |
| live ALSA/TCP 对话入口 | 部分证明 | `runner.py` 有 ALSA/TCP source，支持 `--max-turns/--max-seconds` 有界 live 运行；`generate_live_qwen_acceptance_report.sh` 可启动 live Qwen、记录精确 session 路径并自动分析；历史会话曾跑通 live；当前硬件链路已挂载并可录 probe，`link_status=ok` | `runner.py`、`live_acceptance.py`、`voice_agent_ws/scripts/generate_live_qwen_acceptance_report.sh`、`docs/archived/session_records/voice_agent_session_20260708.md`、`voice_agent_ws/reports/hardware_acceptance/20260715_205247/report.md` | 需要有人对着当前 M260C 运行 live 验收并生成 `ok` 报告 |
| Qwen WAV/图片回放 | 已证明 | `--qwen-wav` 和 `--image` 路径使用同一 Qwen client 和 FSM；当前在线 WAV 报告为 `ok`，带合成 JPEG 的在线图片输入报告为 `ok`；语音输出与本地结构化动作文本已分离，避免朗读 Markdown/JSON | `runner.py`、`online_acceptance.py`、`generate_online_qwen_acceptance_report.sh`、`voice_agent_ws/reports/online_acceptance/20260715_203707/report.md`、`voice_agent_ws/reports/online_acceptance/20260715_203637/report.md`、`test_online_acceptance.py`、`test_runner_action_flow.py` | 真实摄像头画面和 live 多轮仍需当前实证 |
| Qwen Realtime 语音理解和回复 | 部分证明 | 当前在线 WAV 单轮报告为 `ok`；历史 live 调试证明可连续精准对话；`20260708_190248/session.jsonl` 经 session 分析为 `live_qwen_candidate=true`，但因 1 个错误 turn 报告状态为 `warn`；代码已稳定流状态机 | `voice_agent_ws/reports/online_acceptance/20260715_203707/report.md`、`docs/archived/session_records/voice_agent_session_20260708.md`、`voice_agent_ws/reports/session_analysis/20260715_185904/report.md`、`qwen_realtime.py`、`test_qwen_realtime.py` | 需要当前 live 麦克风多轮对话报告 |
| 播放音频回复 | 部分证明 | ALSA/Windows playback 实现；当前 WSL prepare 检测到 `plughw:CARD=Device,DEV=0` 并成功执行 playback probe 命令 | `audio.py`、`m260c_wsl_audio_prepare.sh`、`VOICE_AGENT_DEPLOYMENT.md`、`voice_agent_ws/reports/hardware_acceptance/20260715_205247/report.md` | 仍需 live 对话中验证播放后清缓冲和回声影响 |
| M260C 麦克风和配套扬声器 attach | 已证明 | usbipd 显示 2207:0001 麦克风和 0d8c:0012 扬声器均为 `Attached`；ALSA capture/playback 均可列出配置设备；audio config 已更新；被动 probe 可录制；硬件链路 `link_status=ok` | `m260c_usbipd_auto_attach.ps1`、`m260c_wsl_audio_prepare.sh`、`voice_agent_ws/reports/hardware_acceptance/20260715_205247/report.md` | attach 已证明；受控语音质量需由 live/session 或 `--require-speech` 报告证明 |
| 短期对话上下文 | 已证明 | `ConversationState` 单测，runner 注入 recent summary | `session_state.py`、`test_session_state.py` | live 多轮实际效果仍需真实对话验证 |
| 知识库检索 | 已证明 | SQLite FTS5 索引存在，doctor 检查通过 | `retrieval.py`、`voice_agent_ws/.cache/knowledge.sqlite`、doctor 输出 | 知识内容需要随项目继续维护 |
| 视觉请求入口 | 部分证明 | 本地检测和快照日志已实现；vision acceptance 报告证明禁用时记录 `requested_not_configured`、static snapshot 可复制、runner 写入 `image_status`；Qwen image acceptance 报告证明本地图片事件构造和 JPG/JPEG payload 校验 | `image_capture.py`、`config/vision.json`、`voice_agent_ws/reports/vision_acceptance/20260715_201610/report.md`、`voice_agent_ws/reports/qwen_image_acceptance/20260715_193950/report.md`、`test_vision_acceptance.py`、`test_qwen_image_acceptance.py` | 尚未证明 Qwen 在线图片理解 |
| 动作意图和确认 | 已证明 | FSM 单测、runner action flow 单测、live/Qwen WAV 路径统一处理 transcript 确认/取消 | `action_fsm.py`、`test_action_fsm.py`、`test_runner_action_flow.py` | 真机动作执行仍未验证 |
| `stop` 直执行 | 已证明 | mock dry-run 和单测 | `validate_voice_agent_offline.sh`、`test_action_fsm.py` | 真机 stop adapter 需真实 API 明确后验证 |
| 移动/姿态动作必须二次确认 | 已证明 | FSM 单测覆盖确认、取消、超时、未知动作拒绝 | `test_action_fsm.py` | 真机 adapter 接入后需回归 |
| JSONL handoff bridge | 已证明 | adapter 写入 JSONL，runner 可用 `--actions-config actions.handoff.example.json` 临时切换 handoff overlay；handoff CLI 支持 cursor；command bridge runner 可按 cursor 消费 handoff、调用真实 SDK/API wrapper 并写 result；handoff acceptance 报告证明 `stop` 直入队、移动动作确认后才入队、bridge 消费和 ack | `action_adapters.py`、`action_handoff.py`、`action_bridge.py`、`handoff_acceptance.py`、`voice_agent_ws/config/actions.handoff.example.json`、`voice_agent_ws/logs/action_handoff/actions.jsonl`、`test_handoff_acceptance.py`、`test_action_bridge.py` | 真实机器狗 SDK/API wrapper 尚未配置并执行 |
| 真实 bridge 执行验证 | 部分证明 | 验证工具已实现，能拒绝 simulated ack、dry-run/mock、缺失 `execution_evidence` 和只返回 0 的命令；当前正式日志已经有 `stop` handoff，但没有真实机器狗执行 result，报告为 `fail` | `robot_bridge_acceptance.py`、`action_bridge.py`、`voice_agent_ws/reports/robot_bridge_acceptance/20260715_205742/report.md`、`test_robot_bridge_acceptance.py`、`test_action_bridge.py` | 需要真实机器狗 bridge/API 写入成功执行结果 |

## 稳定性与调试需求

| 需求 | 当前状态 | 当前证据 | 验证命令或文件 | 缺口 |
| --- | --- | --- | --- | --- |
| 本地 VAD 拥有 turn 边界 | 已证明 | `manual_turn_detection=true`，session.update 发送 `turn_detection=null`，单测覆盖 | `config/model.json`、`qwen_realtime.py`、`test_qwen_realtime.py` | 无 |
| 短/低能量 turn 不提交 Qwen | 已证明 | runner 质量门控：min bytes、peak、RMS、voiced_pct | `runner.py`、`config/audio.json` | 真实环境阈值仍需按硬件报告调参 |
| Qwen 错误记录并重连 | 已证明 | `max_reconnect_attempts` 已读取，`reconnect()` 单测覆盖成功和失败 | `qwen_realtime.py`、`test_qwen_realtime.py` | 真实网络断开场景未重新实测 |
| 播放中/播放后清缓冲 | 部分证明 | runner 清 `BufferedFrameSource` 并 post-playback drain；历史调试证明有效 | `runner.py`、`docs/archived/session_records/voice_agent_session_20260708.md` | 当前硬件 live 需回归 |
| 音频质量实验和报告 | 已证明 | 批量录音矩阵、基线校准、质量分析、硬件验收报告脚本；硬件报告区分被动 probe、受控说话样本和 playback-record stimulus，明确被动静音不能证明硬件故障，stimulus 只作为位置/音量敏感的录放闭环诊断 | `docs/audio/m260c_audio_experiment_plan.md`、`docs/audio/m260c_baseline_calibration.md`、`hardware_acceptance.py`、`voice_agent_ws/reports/hardware_acceptance/20260715_205247/report.md` | 当前最终语音质量仍需由明确有人说话的 probe 或 live session 证明 |
| 供电/USB/IP 排查 | 已证明 | 供电排查文档、hardware snapshot 捕获 Windows power 和 usbipd | `docs/audio/m260c_power_audio_debug_20260709.md`、`capture_audio_hardware_snapshot.sh` | Surface/Hub A/B 严格实验未完成 |
| 离线总验收 | 已证明 | 87 个单元测试通过，doctor 无 fail，dry-run、handoff acceptance、vision acceptance 和 WAV replay 通过 | `voice_agent_ws/reports/offline_acceptance/20260715_210357/report.md`、最新 `python3 -m unittest discover` 输出、`validate_voice_agent_offline.sh` | 无 |
| handoff bridge 验收 | 已证明 | 本地 JSONL bridge 契约报告为 `ok`，覆盖 direct stop、confirmed motion、cursor 和 simulated ack；command bridge 单测证明真实 wrapper 形态的 result 可被 robot bridge 验收器接受 | `voice_agent_ws/reports/handoff_acceptance/20260715_201610/report.md`、`generate_handoff_acceptance_report.sh`、`test_action_bridge.py` | 仍需真实机器狗 bridge/API 消费并物理执行 |
| 视觉本地验收 | 已证明 | 本地视觉契约报告为 `ok`，覆盖 disabled-request、static snapshot 和 runner session `image_status` | `voice_agent_ws/reports/vision_acceptance/20260715_201610/report.md`、`generate_vision_acceptance_report.sh` | 仍需 Qwen 在线图片理解报告 |
| Qwen 图片事件验收 | 已证明 | 离线 fake WebSocket 报告检查 `input_audio_buffer.append`、`input_image_buffer.append`、`input_audio_buffer.commit`、`response.create` 顺序、图片字段和 `jpeg_payload_validation`；在线带合成 JPEG 报告为 `ok`，证明真实网络/API 下 image turn 进入 Qwen 会话且无错误 | `voice_agent_ws/reports/qwen_image_acceptance/20260715_193950/report.md`、`voice_agent_ws/reports/online_acceptance/20260715_203637/report.md`、`generate_qwen_image_acceptance_report.sh`、`test_qwen_image_acceptance.py`、`test_qwen_realtime.py` | 真实摄像头画面语义理解仍可作为后续增强验收 |
| 总目标审计 | 部分证明 | 审计报告显示 `ok=5 warn=2 fail=1 missing=0`，并在硬件 gate 明确记录 `link_status=ok`；最新 stimulus 诊断受位置/音量影响失败但只归类为 `warn`；在线 Qwen WAV 和 Qwen 图片输入已为 `ok`，历史 live session、真人语音质量和真实 bridge 仍阻塞 complete | `voice_agent_ws/reports/goal_audit/20260715_210401/report.md` | 需要重跑并达到 `complete=true` |
| 在线 Qwen WAV 验收 | 已证明 | 在线验收报告工具运行 `--qwen-wav`、解析 session 并执行 `--require-qwen` 分析；当前报告为 `ok`，有 transcript、assistant、Qwen events、无 error，并记录本地结构化动作文本 | `voice_agent_ws/reports/online_acceptance/20260715_203707/report.md`、`voice_agent_ws/logs/voice_agent/20260715_203704/session.jsonl`、`online_acceptance.py`、`test_online_acceptance.py` | live 麦克风多轮仍需当前报告 |
| 硬件总验收 | 部分证明 | 当前报告证明 USB/IP Attached、ALSA capture/playback 可见、probe 录制成功，`link_status=ok`；被动 probe 不要求有人说话，低 RMS/无 voiced 只作为质量摘要；playback-record stimulus 可作为录放闭环诊断，但不替代真实人声位置/距离条件 | `voice_agent_ws/reports/hardware_acceptance/20260715_205247/report.md` | 完整语音质量需要受控说话样本：运行 `generate_hardware_acceptance_report.sh --require-speech` 或 live session 分析 |
| live session 证据报告 | 部分证明 | session 分析器已实现，可对历史 live Qwen 日志生成 JSON/Markdown 报告；live acceptance 包装器会启动有界 live 会话并自动执行 `--require-qwen --min-turns 2` 分析；goal audit 已优先读取 `reports/live_acceptance/`，没有该报告时才 fallback 到旧 session analysis | `session_analysis.py`、`live_acceptance.py`、`goal_audit.py`、`test_session_analysis.py`、`test_live_acceptance.py`、`voice_agent_ws/scripts/analyze_voice_session.sh`、`voice_agent_ws/scripts/generate_live_qwen_acceptance_report.sh` | 需要对当前最新 live Qwen 对话重新生成 `ok` 报告 |

## 当前不能标记完成的原因

尽管离线框架已经比较完整，以下证据仍缺失，因此不应把 goal 标记为 complete：

- `voice_agent_ws/reports/goal_audit/20260715_210401/report.md` 当前为 `Complete: false`。
- 当前硬件链路已经挂载并可录可放；默认被动 probe 没有要求有人说话，因此低 RMS/无 voiced 不能作为硬件故障证据。playback-record stimulus 能证明录放闭环可录到已知语音源，但位置/音量/房间声学敏感，仍缺当前 live Qwen 多轮 session 或真人受控语音质量报告。
- 当前没有最新的 live Qwen Realtime 多轮语音对话报告；已有有界 live acceptance 工具、session 分析工具、在线 Qwen WAV/图片验收工具和历史 live 报告能力。当前在线 Qwen WAV 和带合成 JPEG 的图片输入验收已经在真实网络/API 下通过。
- 当前没有真实机器狗 API，也没有真实 bridge 消费 `jsonl_handoff` 并物理执行动作的证据；默认 action handoff 已有 `stop` 输入，但 `results.jsonl` 尚无真实执行回执。
- 视觉模块本地快照和日志契约已通过验收，Qwen Realtime 图片事件构造和合成 JPEG 在线输入已通过验收；真实摄像头画面语义理解还可以作为后续增强证据。

## 下一步验收顺序

1. 当前设备已 Attached。先保持 WSL 音频准备状态：

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate --release-windows-audio
voice_agent_ws/scripts/generate_hardware_acceptance_report.sh
```

2. 若要把硬件语音质量作为独立 gate，必须在明确有人对着 M260C 说话时运行受控 probe：

```bash
voice_agent_ws/scripts/generate_hardware_acceptance_report.sh --require-speech --duration 6
```

默认不带 `--require-speech` 的报告只证明链路和记录质量摘要，不用静音环境判断硬件故障。

3. 默认硬件链路报告无 `fail` 后，运行 live 对话：

```bash
voice_agent_ws/scripts/run_voice_agent.sh --audio-source alsa
```

4. 在网络/API 可用且用户确认允许把选定 WAV 音频和可选图片发送到 DashScope/Qwen Realtime 时，先用历史 WAV 生成当前 Qwen 回放验收报告：

```bash
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh
voice_agent_ws/scripts/generate_online_qwen_acceptance_report.sh --wav path/to/input.wav --image path/to/frame.jpg
```

5. 首选运行有界 live 验收；运行期间需要有人按预定距离/方向对着 M260C 说至少两轮：

```bash
voice_agent_ws/scripts/generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60 --min-turns 2
```

也可以手动保存 live 对话对应 `logs/voice_agent/YYYYMMDD_HHMMSS/session.jsonl`，再生成 session 分析报告：

```bash
voice_agent_ws/scripts/analyze_voice_session.sh --session voice_agent_ws/logs/voice_agent/YYYYMMDD_HHMMSS/session.jsonl --require-qwen --min-turns 2
```

6. 检查报告中多轮 transcript、assistant_text、qwen_event_types、audio_metrics、image_status、action_result 是否完整。

7. 真机 API 明确后，用 `voice_agent_ws/scripts/run_voice_agent.sh --actions-config actions.handoff.example.json ...` 让确认后的动作进入 JSONL handoff。复制 `voice_agent_ws/config/action_bridge.example.json` 为本地配置，把每个动作替换成真实 SDK/API wrapper，然后用 `voice_agent_ws/scripts/run_action_bridge.sh --config config/action_bridge.local.json` 消费 handoff。wrapper 成功时必须输出一行 JSON 执行证据；只返回 0、simulated ack、dry-run/mock 都不算完成。也可以新增 `RealDogAdapter`，但不能绕过本地 FSM 和动作白名单。

8. 所有前置报告完成后运行总审计：

```bash
voice_agent_ws/scripts/generate_goal_audit_report.sh
```
