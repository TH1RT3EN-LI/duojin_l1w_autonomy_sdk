# M260C Voice Agent 会话覆盖索引（2026-07-08 至 2026-07-09）

## 目的

本文件根据当前 Codex 会话 JSONL：

```text
/home/wuzg/.codex/sessions/2026/07/08/rollout-2026-07-08T16-19-45-019f40cf-c157-7a60-8ba5-2ee9cffc93a7.jsonl
```

回查 2026-07-08 至 2026-07-09 的每轮用户请求、实现动作和文档覆盖情况。它不是替代原始长文档，而是一个索引：以后要查某个阶段的结论，应先从这里跳到对应文档。

## 覆盖状态

| 阶段 | 用户问题或目标 | 主要成果 | 现有文档 |
| --- | --- | --- | --- |
| 初始实现 | 根据前任计划实现第一版 voice agent | 建立 `voice_agent_ws`、`m260c_voice_agent` 包、Qwen Realtime、VAD、知识库、动作 FSM、日志、测试、部署脚本 | `docs/architecture/voice_agent_plan.md`、`VOICE_AGENT_DEPLOYMENT.md` |
| 完整测试入口 | 如何跑“麦克风输入 -> Qwen -> 扬声器播放” | 明确密钥、依赖、ALSA 设备、完整运行命令 | `VOICE_AGENT_DEPLOYMENT.md`、`voice_agent_ws/README.md` |
| PowerShell usbipd 自动挂载 | 用 `docs/archived/legacy_intro` 信息智能识别 M260C | 新增 `m260c_usbipd_auto_attach.ps1`，按 VID:PID/描述识别麦克风、扬声器、可选串口，不依赖 busid | `VOICE_AGENT_DEPLOYMENT.md`、`docs/archived/session_records/voice_agent_session_20260708.md` |
| WSL 侧配套准备 | `arecord -l`、`aplay -l` 无结果 | 新增 `m260c_wsl_audio_prepare.sh`，从 WSL 调用 PowerShell attach，等待 capture/playback，写入 `audio.json`，录音/播放 probe | `VOICE_AGENT_DEPLOYMENT.md`、`docs/archived/session_records/voice_agent_session_20260708.md` |
| 扬声器端点纠正 | M260C 有配套扬声器，不只是麦克风 | 将 `0d8c:0012` 从“忽略项”改为 companion speaker/playback endpoint；完整对话/AEC 验证必须同时接入 | `VOICE_AGENT_DEPLOYMENT.md`、`docs/archived/session_records/voice_agent_session_20260708.md` |
| 插拔后自动识别 | Windows 拔插后 busid 会变 | 确认脚本按 `2207:0001`、`0d8c:0012`、`1a86:55d4` 动态重选 busid | `VOICE_AGENT_DEPLOYMENT.md` |
| 管理员权限与 busy 扬声器 | `usbipd attach 2-5` 因 Windows Audio 占用失败 | 增加 `-ReleaseWindowsAudio`、一键管理员 CMD、`--elevate --release-windows-audio`；记录 Codex 不能直接获得管理员 PowerShell | `VOICE_AGENT_DEPLOYMENT.md`、本文件“USB/IP 细节补充” |
| PowerShell 参数误用 | 用户在脚本完成后单独输入 `-Verify` | 明确 `-Verify` 是脚本参数，必须随脚本命令一起执行，不能在提示符下单独输入 | 本文件“USB/IP 细节补充” |
| Qwen `buffer too small` | 短音频或空音频提交失败 | 记录失败 turn 的字节数、RMS、peak；失败后保存 WAV/日志、重连继续监听；后续通过质量门控和流状态机修复 | `docs/archived/session_records/voice_agent_session_20260708.md` |
| Qwen dated model | 选择较便宜的 flash realtime 日期版本 | 读取本机 key 文件中的模型候选，默认切到 `qwen3.5-omni-flash-realtime-2026-03-15` | `docs/archived/session_records/voice_agent_session_20260708.md` |
| 录音质量批量测试 | voice-agent 内录音不如离线样本 | 新增 `analyze_audio_quality.py`、`m260c_record_quality_batch.sh`；确认 0708 1830 低电平，0708 1842 改善 | `docs/archived/session_records/voice_agent_session_20260708.md`、`docs/audio/m260c_audio_experiment_plan.md` |
| 空 transcript 播放门控 | Qwen transcript 为空但日志有回复 | 从“空 transcript 不播放”改为“有 assistant 内容就可播放”，只跳过无内容响应 | `docs/archived/session_records/voice_agent_session_20260708.md` |
| Realtime 流状态机 | 模型回答滞后、错轮 | `turn_detection: null` 显式关闭服务端 VAD；等待并 drain `response.done`/尾事件；新增 fake websocket 测试 | `docs/archived/session_records/voice_agent_session_20260708.md` |
| 收音矩阵工具 | 设计可复现外场批量录音任务 | 新增 profile、矩阵录音、质量汇总、实验计划、验收指标 | `docs/audio/m260c_audio_experiment_plan.md` |
| `--no-enter` | 远距离无法每句按 Enter | 为矩阵脚本增加 `--no-enter`，场景开始确认一次，场景内倒计时连续录制 | `docs/audio/m260c_audio_experiment_plan.md` |
| `--force-reset-usb` 风险 | reset USB 故障，不 reset 反而可用 | 记录不要默认使用 reset；仅当 usbipd 显示 attached 但 WSL 无法恢复时才考虑 | `VOICE_AGENT_DEPLOYMENT.md`、本文件“USB/IP 细节补充” |
| 基线校准 | 0702 和 0708 差异是否来自录制参数 | 新增 `baseline_calibration.tsv`、`m260c_record_baseline_calibration.sh`、`compare_audio_baselines.py`；把 16 条缩到 004-008 | `docs/audio/m260c_baseline_calibration.md` |
| 192203 部分录音 | 完成 `no_countdown` 后停止，标注 50cm/45deg | 将 run metadata 修正为约 0.5m/45deg；分析显示过热/削波风险 | `docs/audio/m260c_baseline_calibration.md`、`docs/audio/m260c_power_audio_debug_20260709.md` |
| 193524 0deg 远场 | 新录 0deg/1m，后修正为 1.1m | 标注为 1.1m/0deg；10 条均 ok，mean RMS 1088，作为办公室可用基线 | `docs/audio/m260c_baseline_calibration.md`、`docs/audio/m260c_power_audio_debug_20260709.md` |
| 小房间 no-enter 完整录制 | 1-16 连续录制，后半段“炸” | 新增固定矩阵 `baseline_smallroom_1m_0deg_full_no_enter.tsv`；分析显示 001-004 高、005-016 低 | `docs/audio/m260c_power_audio_debug_20260709.md` |
| no-enter 是否直接致硬件音质差 | 用户全程未移动，后半段变差 | 新增诊断矩阵 `baseline_smallroom_noenter_diagnostics.tsv`；逐条 Enter 和 8s 间隔仍失败，排除单纯 no-enter | `docs/audio/m260c_power_audio_debug_20260709.md` |
| 是否录到笔记本麦克风 | 排查设备身份 | 快照确认 capture 是 `2207:0001 XFM-DP-V0.0.18`，扬声器是 `0d8c:0012` playback | `docs/audio/m260c_power_audio_debug_20260709.md` |
| 插拔后状态 | 拔插后再看 | 沙箱内 `/dev/snd` 不可见是 Codex 隔离；真实 WSL `arecord -l` 正常，但新录音更近静音 | `docs/audio/m260c_power_audio_debug_20260709.md` |
| WSL prepare 首次 attach 只完成 Windows 阶段 | 用户发现第一次没有 probe，第二次才录播 | 首次从 Shared 变 Attached 时可能只完成 Windows 侧 attach；二次运行进入 WSL probe | 本文件“USB/IP 细节补充” |
| 供电假设 | Surface 电池模式下逐轮衰减，插电后恢复 | 本地证据强支持供电/USB 电源状态问题；公开资料未找到同型号直接案例 | `docs/audio/m260c_power_audio_debug_20260709.md` |

## USB/IP 细节补充

这些细节在会话中反复出现，之前只分散写在部署说明和复盘里，现集中记录。

### `/dev/snd` 基本上不太可能出现结果

这是权限问题，实际上从其他方面可以验证设备已经装上 WSL。

### Codex 为什么不能直接替你完成所有 PowerShell 操作

Codex 可以从 WSL 调用 `powershell.exe`，但不能继承或创建你的管理员 PowerShell 提升令牌。`usbipd bind --force`、停止 Windows Audio 服务、释放被 Windows 占用的 USB speaker endpoint 都可能需要管理员权限。因此：

- 普通枚举、`usbipd list`、非管理员 attach 有时可由 Codex 执行。
- 需要 UAC 的 bind/release 操作必须由用户确认管理员窗口，或通过 `m260c_windows_admin_attach.cmd` 自提升。

### `Shared`、`Shared (forced)`、`Attached` 的区别

- `Shared`：Windows 允许 usbipd 共享该 USB 设备，但设备还没有进入 WSL。
- `Shared (forced)`：已经 force-bind，但仍可能被 Windows 软件占用。
- `Attached`：设备已经转交给 WSL，Linux 才可能出现 `arecord -l` 或 `aplay -l`。

因此 `usbipd list` 显示 `Shared` 时，`arecord -l` / `aplay -l` 没结果是正常的；它还没有真正 attach。

### 扬声器 `Device busy`

`0d8c:0012 USB Audio Device` 是配套播放端。如果 attach 时出现：

```text
Device busy
The device appears to be used by Windows
```

优先用：

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate --release-windows-audio
```

或管理员 PowerShell：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\m260c_usbipd_auto_attach.ps1 -ElevateIfNeeded -ReleaseWindowsAudio -Verify
```

脚本会临时停止 Windows Audio，attach 结束后再启动服务。

### 首次 attach 后为什么可能要再跑一次

如果第一次运行前两个端点都是 `Shared`，脚本可能只完成 Windows 侧 attach 阶段。此时输出类似：

```text
Attach complete. Re-run 'usbipd list' if you want to confirm the Windows-side state.
```

这说明 Windows 侧已经把设备交给 WSL，但 WSL 侧 probe 尚未进入或需要等待枚举稳定。再次运行 `m260c_wsl_audio_prepare.sh` 时，如果设备已经是 `Attached`，脚本会继续执行：

```text
Detected capture device
Updated audio.json
Recording 2-second probe
Playing probe
```

### `--force-reset-usb` 不是默认恢复手段

会话中验证过：在某些状态下 reset USB 会让问题变坏，而不 reset 反而可用。当前原则：

- 默认不要使用 `--force-reset-usb`。
- 只有当 usbipd 显示端点已 `Attached`，但 WSL 长时间无法恢复 `/dev/snd` 或 ALSA 设备时，再把 reset 当作最后手段。
- 若问题表现为 WAV 低电平、近静音或逐轮衰减，优先查供电、线材、Hub 和 Windows 电源管理。

## 文档缺口处理结果

本轮回查后补上的内容：

- 新增本文件，作为会话级覆盖索引。
- 在 `VOICE_AGENT_DEPLOYMENT.md` 增加 USB/IP 故障分支和 `-Verify`、首轮 attach、`--force-reset-usb` 的解释。
- 在 `docs/archived/session_records/voice_agent_session_20260708.md` 增加“未写进早期复盘的 USB/IP 细节”。
- `docs/audio/m260c_power_audio_debug_20260709.md` 已覆盖供电相关的后半程排查。

仍需靠后续实验补充的内容：

- Surface Pro 7+ 电池模式、AC 模式、独立供电 Hub 的严格 A/B 数据。
- Windows USB selective suspend 具体当前配置是否影响 M260C，需要稳定可复现的对照实验。
- 真机机械狗上电、扬声器回放和电机/风扇噪声下的外场矩阵。
