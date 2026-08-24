# M260C 基线校准：录制流程与房间声学分离

## 摘要

本文说明如何建立 M260C 每日基线，并把设备状态、录制流程和房间声学分开判断。它适合在怀疑录音质量退化时先读，再决定是否进入外场矩阵或 USB 供电排查。

## 目标

2026-07-02 和 2026-07-08 的录音质量差异不能简单归因于某一个脚本参数。0702 是收音较好的小房间，0708 是开阔办公室；房间声学、反射、背景噪声、说话距离和人声方向都可能比录制脚本参数更重要。

本基线校准模块的目标是把这些因素分开：

- 先确认硬件和 ALSA 看到的采集参数是否一致。
- 在同一房间、同一距离、同一角度下，只改变一个录制流程参数。
- 再把同样流程搬到另一个房间，判断房间声学造成的差异。
- 最后选择一个可复现的“每日基线”作为后续外场矩阵实验的控制组。

## 为什么这些流程参数会影响结果

这些参数通常不会改变麦克风硬件本身，但会改变我们测到的数据。

`device`：

- `hw:0,0` 和 `hw:CARD=XFMDPV0018,DEV=0` 理论上应指向同一个 M260C UAC 采集端。
- 如果同一物理环境下两者结果不同，说明 ALSA 路由、卡号枚举、设备占用或配置并不等价。
- 因此 device alias 是“等价性检查”，不是预期的音质调节手段。

`countdown`：

- 倒计时不会让麦克风变好。
- 它的作用是减少操作者反应时间误差：人不会在录音刚开始的瞬间才准备说话，也不容易错过开头。
- 如果无倒计时只表现为 `voiced_pct` 和 `rms` 下降，而峰值和听感仍正常，说明主要是测量窗口包含更多空白。
- 如果无倒计时录音变炸或削波，则不是倒计时本身解释的，需要查房间、距离、音量或设备状态。

`duration`：

- 更长窗口会把更多静音和房间底噪算进整段 RMS，可能降低 `voiced_pct`。
- 但更长窗口也能容纳说话开始较晚、短暂停顿或较长指令。
- 因此 3s、4s、5s 的比较用于判断“统计稀释”和“真实质量”之间的差异。

`flow`：

- `per_prompt` 每条都按 Enter，时机更可控，但远距离实验不方便。
- `continuous` 只在场景开始前确认，适合远距离或外场，但容易因为操作者节奏不稳导致开头或结尾偏移。

## 历史批次结论

已知历史参数：

| 批次 | 位置 | device | duration | countdown | 样本 | 质量结论 |
| --- | --- | --- | ---: | --- | ---: | --- |
| 20260702_154827_core | 小房间 | `hw:0,0` | 3s | 3s | 16 | `rms=1344`、`voiced_pct=36.71`、16 ok |
| 20260708_183004 | 开阔办公室 | `hw:CARD=XFMDPV0018,DEV=0` | 4s | 不确定/旧流程 | 16 | `rms=376`、`voiced_pct=10.88`，多数 low/silence |
| 20260708_184223 | 开阔办公室 | `hw:0,0` | 3s | 3s | 16 | `rms=1094`、`voiced_pct=34.29`，14 ok |

这说明恢复 3s + 倒计时后，0708 办公室样本显著接近 0702；但仍不能证明流程参数是唯一原因。0702 小房间声学更好，这是必须单独验证的变量。

## 文件

- `voice_agent_ws/config/baseline_calibration.tsv`：基线校准 case。
- `voice_agent_ws/scripts/m260c_record_baseline_calibration.sh`：按 case 录音。
- `voice_agent_ws/scripts/capture_audio_hardware_snapshot.sh`：保存 ALSA/USB/声卡快照。
- `voice_agent_ws/scripts/compare_audio_baselines.py`：比较历史批次和新批次。
- `voice_agent_ws/scripts/analyze_audio_quality.py`：生成质量 CSV。
- `voice_agent_ws/scripts/summarize_audio_experiments.py`：按 case 汇总评分。

## 执行顺序

第一步，确认历史差异：

```bash
cd ~/ros
voice_agent_ws/scripts/compare_audio_baselines.py
```

第二步，在当前房间跑同房间流程校准：

```bash
cd ~/ros
voice_agent_ws/scripts/m260c_record_baseline_calibration.sh --site same_room
```

这会依次比较：

- `hw:0,0`
- `hw:CARD=XFMDPV0018,DEV=0`
- 3s、4s、5s 窗口
- 有无倒计时
- 每条按 Enter 与连续录制

默认只录第 4-8 条提示词，共 5 条：

- `004 小车左转`
- `005 小车右转`
- `006 小车过来`
- `007 小车休眠`
- `008 小车自主建图`

选择这 5 条是为了缩短每个 case 的时间，同时保留短命令、方向命令和较长命令。它不是完整识别率测试；它用于快速确定录制流程和房间声学对基线音质的影响。

第三步，在另一个房间只跑房间参考 case：

```bash
voice_agent_ws/scripts/m260c_record_baseline_calibration.sh --case room_reference
```

这个 case 必须保持同样距离、角度、扬声器状态和说话方式，只改变房间。

第四步，查看报告：

```bash
voice_agent_ws/scripts/summarize_audio_experiments.py voice_agent_ws/recordings/baseline_calibration/RUN_ID
voice_agent_ws/scripts/compare_audio_baselines.py \
  m260c_offline_dev/recordings/command_samples/20260702_154827_core \
  voice_agent_ws/recordings/quality_batch/20260708_184223 \
  voice_agent_ws/recordings/baseline_calibration/RUN_ID
```

## 验收

合适的每日基线应满足：

- WAV 为 `16 kHz / 16-bit / mono`。
- `clip_pct <= 0.01%`。
- 近场 0.5 m 正面安静场景：`rms >= 900`，`voiced_pct >= 30%`。
- `ok_rate >= 0.8`。
- `hw:0,0` 与 `hw:CARD=XFMDPV0018,DEV=0` 的差异应小于房间差异。
- 3s/4s/5s 如果只改变整段 RMS 和 `voiced_pct`，说明窗口主要是统计因素。
- 若同一流程在小房间明显优于办公室，外场优化应优先处理物理声学、摆放、距离和噪声，而不是盲调 VAD。

## 使用结论的方式

如果校准结果显示流程参数影响很小：

- 固定使用历史可复现流程：`hw:0,0`、3s、3s 倒计时、16k/S16_LE/mono。
- 后续重点优化房间、距离、角度、机器人噪声和扬声器回灌。

如果 device alias 差异明显：

- 固定使用表现更稳定的设备名。
- 检查 `hardware_snapshot/` 里的 `arecord_l.txt`、`proc_asound_cards.txt`、`stream*.txt`。

如果无倒计时/连续流程明显变差：

- 外场录音任务要使用倒计时或语音提示节拍。
- live agent 继续依赖本地 VAD，不要用固定窗口模拟真实对话。

如果办公室或外场明显差：

- 不要把差异归因到 Qwen 或 VAD。
- 优先尝试缩短距离、调整阵列朝向、降低环境噪声、减少反射、隔离扬声器回灌。

如果同一房间内从可用状态快速衰减到低电平或近静音：

- 不要继续把问题归因到 `no-enter`、倒计时或窗口长度。
- 先检查 Surface 是否接电、USB 线/Hub/端口、Windows 电源方案和 `usbipd` attach 状态。
- 参考 `docs/audio/m260c_power_audio_debug_20260709.md` 的供电排查时间线和复测标准。
