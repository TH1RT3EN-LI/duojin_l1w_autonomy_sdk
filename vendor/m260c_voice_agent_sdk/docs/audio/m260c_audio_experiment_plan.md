# M260C 收音实验计划与批量录音流程

## 摘要

本文定义 M260C 收音实验的变量、批量录音流程和质量分析方式。它用于把现场音频问题变成可复现的实验，而不是依靠一次录音听感或临时调参判断。

## 目标

本计划用于系统验证 M260C 在不同距离、角度、噪声、扬声器播放和机器人状态下的收音质量。最终目标不是只得到一次好录音，而是形成可复现、可比较、可现场快速调参的实验模块，为机械狗外部环境部署提供依据。

本模块坚持四个原则：

- 先复现安静室内基线，再做外场压力测试。
- 一次只改变一个主要物理变量，避免无法解释结果。
- 每次录音必须保存场景变量、配置哈希、设备名和 WAV。
- 采集、音频质量分析、VAD/Qwen 回放和总结报告可以分阶段重跑。

## 依据

本计划来自三类信息：

- 2026-07-08 voice agent 调试复盘：固定 `arecord` 基线已恢复到 `rms=1094`、`voiced_pct=34.29`、`snr=28.25`，说明采集硬件链路可用。
- 厂商资料：M260C 降噪音频为 `16 kHz / 16-bit / mono` UAC 输出；模块有定向降噪但仍会采集所有声音；拾音距离不能靠软件限定；麦克风音量过大或过小都会影响识别；回声消除依赖扬声器参考信号且不能完全屏蔽回声。
- 当前软件架构：live agent 使用本地 VAD 手动切段，Qwen Realtime 服务端 VAD 已显式关闭；因此外场效果主要取决于采集质量、本地 VAD 门控、播放后清缓冲和环境噪声。

## 文件

- `voice_agent_ws/config/recording_experiments.tsv`：实验场景矩阵。
- `voice_agent_ws/config/audio_profiles.json`：可版本化的现场音频 profile。
- `voice_agent_ws/scripts/m260c_record_experiment_matrix.sh`：按矩阵批量录音。
- `voice_agent_ws/scripts/analyze_audio_quality.py`：分析 WAV 质量。
- `voice_agent_ws/scripts/summarize_audio_experiments.py`：按场景汇总评分。
- `voice_agent_ws/scripts/apply_audio_profile.py`：列出或应用音频 profile。
- `voice_agent_ws/scripts/m260c_record_quality_batch.sh`：旧式单批命令词基线录音，保留用于快速复核。
- `docs/audio/m260c_baseline_calibration.md`：先分离录制流程、设备别名、窗口长度和房间声学，再进入外场矩阵。
- `docs/audio/m260c_power_audio_debug_20260709.md`：记录 2026-07-09 低电平、近静音、插电恢复和 USB 供电假设排查。

## 实验变量

矩阵中的每一行是一种场景：

- `distance_m`：0.5 m、1.0 m、1.5 m 等。
- `angle_deg`：0、90、180 等，表示说话者相对麦克风阵列方向。
- `speaker_mode`：`silent`、`low_reply`、`normal_reply` 等。
- `noise_mode`：`quiet`、`room_noise`、`robot_noise` 等。
- `robot_state`：`tabletop`、`robot_powered_idle`、`robot_noisy` 等。
- `voice_style`：`normal`、`soft` 等。
- `duration_sec`、`countdown_sec`、`repeats`：控制录音窗口和重复次数。

优先顺序：

1. 安静基线：0.5 m 正面、1.0 m 正面。
2. 角度：90 度、180 度。
3. 距离：1.5 m 或更远。
4. 噪声：室内噪声、风扇、电机或外部环境。
5. 扬声器：低音量、正常音量、连续播报。
6. 机器人状态：通电空闲、风扇/电机/移动环境。

## 执行

先确认设备：

```bash
voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh --elevate
```

列出可用 profile：

```bash
voice_agent_ws/scripts/apply_audio_profile.py --list
```

先用 baseline profile：

```bash
voice_agent_ws/scripts/apply_audio_profile.py baseline_lab
```

只跑安静基线：

```bash
voice_agent_ws/scripts/m260c_record_experiment_matrix.sh --phase baseline
```

远距离录音时，不适合每句话都回到键盘前按 Enter。可以用 `--no-enter`：

```bash
voice_agent_ws/scripts/m260c_record_experiment_matrix.sh --phase baseline --no-enter
```

这个模式仍会在每个场景开始前要求确认一次；确认后，同一场景内所有提示词按倒计时连续录制。换距离、角度、扬声器或噪声状态时，脚本会进入下一个场景并再次等待确认。

跑单个场景：

```bash
voice_agent_ws/scripts/m260c_record_experiment_matrix.sh --scenario baseline_0p5m_0deg_silent
```

跑完整矩阵：

```bash
voice_agent_ws/scripts/m260c_record_experiment_matrix.sh --phase all
```

脚本会生成：

```text
voice_agent_ws/recordings/experiments/YYYYMMDD_HHMMSS/
  run_meta.json
  recording_experiments.tsv
  manifest.tsv
  quality_all.jsonl
  quality_all.csv
  summary.json
  summary.csv
  summary.md
  SCENARIO_ID/*.wav
```

## 验收标准

单条 WAV：

- 格式必须为 `16 kHz / mono / 16-bit PCM`。
- 时长应接近场景 `duration_sec`。
- `clip_pct <= 0.01%`，峰值不应长期贴近 `32768`。
- 普通近场 `rms` 建议约 `550-5000`。
- `voiced_pct` 对普通命令建议不低于 `20%`。
- `snr_db_est` 建议不低于 `12 dB`，室内基线应明显更高。

场景级：

- 安静基线应接近或超过此前复测：`rms` 约 `1000+`、`voiced_pct` 约 `30%+`、`snr_db_est` 约 `25 dB+`。
- `ok_rate >= 0.8` 才能认为该场景稳定。
- 任何 `clip_risk` 都要人工听音并检查音量或参考信号。
- 噪声/机器人场景即使 `status=review` 也不一定失败，但必须和同日安静基线对照。

汇总器命令：

```bash
voice_agent_ws/scripts/summarize_audio_experiments.py voice_agent_ws/recordings/experiments/RUN_ID
```

## Profile 调整规则

不要现场直接手改 `audio.json`。先切 profile：

```bash
voice_agent_ws/scripts/apply_audio_profile.py far_field_quiet
voice_agent_ws/scripts/apply_audio_profile.py noisy_field
voice_agent_ws/scripts/apply_audio_profile.py echo_heavy
```

使用建议：

- 远场漏检：试 `far_field_quiet`，它降低能量门槛并增加 pre-roll。
- 噪声误触发：试 `noisy_field`，它提高起音确认和最小有效语音比例。
- 播放回声误触发：试 `echo_heavy`，它增加播放后 drain 时间并提高起音门槛。
- 每次切 profile 后都重新跑至少一个 baseline 场景，确认没有破坏近场基线。

`apply_audio_profile.py` 默认会创建 `audio.json.bak.TIMESTAMP`，便于回滚。

## 外场顺序

建议按以下顺序推进：

1. 室内桌面 baseline，确认软件和设备正常。
2. 机械狗通电但不移动，确认供电、风扇和 USB 线影响。
3. 扬声器低音量播放，观察回灌。
4. 扬声器正常音量播放，观察回灌和 clip。
5. 机器人环境噪声或户外环境，不播放。
6. 机器人环境噪声或户外环境，同时播放。

只有上一阶段指标可解释，再进入下一阶段。

## 供电优先排查

2026-07-09 小房间和办公室 probe 显示，M260C 可能在 Surface Pro 7+ 电池模式、USB/IP 重新枚举、线材或端口供电不稳定时进入低增益或近静音状态。完整排查见 `docs/audio/m260c_power_audio_debug_20260709.md`。

因此出现以下情况时，不要先调 VAD、profile 或 Qwen：

- `mean_rms < 300`。
- `voiced_pct < 10%`。
- 多条 WAV 听感接近静音、破碎或忽大忽小。
- `arecord -l` 正常但录音仍几乎没有有效人声。

先检查：

1. Surface 是否接外部电源。
2. 电量和 Windows 电源方案。
3. M260C 是否通过短线或带独立供电 Hub 连接。
4. `usbipd list` 是否仍显示 `2207:0001` 和 `0d8c:0012` 都是 `Attached`。
5. 新 run 的 `hardware_snapshot/windows_power_state.txt` 和 `hardware_snapshot/windows_usbipd_list.txt`。

外场验收时，默认使用稳定外接电源或独立供电 Hub。电池模式只能作为单独压力变量，不应作为默认基线。

## 后续扩展

当前模块先解决采集质量和本地指标。后续可以加两类离线重放：

- VAD 重放：同一批 WAV 用不同 profile 重跑本地 VAD，统计漏检和误触发。
- Qwen 重放：同一批 WAV 固定模型和 prompt 重跑 Qwen，统计 transcript 非空率、意图正确率和响应错轮风险。
