# M260C 供电相关音质异常排查记录（2026-07-09）

## 摘要

本文是 M260C 低电平和近静音异常的过程性排查记录。当前价值在于提醒维护者优先检查供电、线材、Hub、Windows USB 电源管理和 usbipd 状态，而不是把异常直接归因于 VAD 或 Qwen。

## 结论

2026-07-09 晚间的连续排查显示，M260C 的录音质量异常不能解释为 `--no-enter`、ALSA 参数、设备选错、房间声学或 Qwen/VAD 问题。当前最可信的解释是：

> Surface Pro 7+ 在未接外部电源、电量下降、USB/IP 设备反复 attach 或 USB 供电状态不稳定时，M260C 麦克风端的前端 DSP/AGC/降噪链路可能进入低增益或近静音状态。插入笔记本电源后，链路出现恢复，但仍有短时间内逐轮衰减，说明还需要把供电、线材、Hub 和 Windows USB 省电策略作为正式实验变量。

这不是公开资料中已找到的 Surface Pro 7+ 同型号同症状定论。公开检索没有找到“Surface Pro 7+ + USB 麦克风 + 电池模式导致 RMS 逐轮下降”的直接案例。外部资料只能支持背景事实：Surface Pro 7/7+ 是便携设备，USB 设备受 Windows 电源管理影响；Windows USB selective suspend 的设计目标之一就是在便携电脑上节省电量；USB 设备可能进入低功耗状态。真正把问题指向供电的是本地录音批次的时间线和指标。

## 外部资料边界

已查到的相关资料：

- Microsoft Learn 的 USB selective suspend 文档说明，该功能允许 hub driver 单独挂起某个 USB 端口，并明确说这对便携电脑节省电量有用；文档还说明 selective suspend 默认启用。参考：<https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/usb-selective-suspend>
- Microsoft Learn 的 USB power management 总览说明 Windows WDM 电源模型会与 USB 设备电源管理交互。参考：<https://learn.microsoft.com/en-us/windows-hardware/drivers/usbcon/usb-power-management>
- Surface Pro 7/7+ 公开规格显示该系列是轻薄二合一设备，端口数量有限，包含 USB-A/USB-C 和电池供电场景。公开检索未发现同型号公开报告与本次完全相同的“USB 麦克风逐轮低电平”案例。

因此，本次判断应写成“本地证据高度支持供电/USB 电源状态问题”，而不是“已被公开案例证明”。

## 设备身份确认

反复排查确认，录到的不是笔记本内置麦克风。

M260C 麦克风端在 WSL/ALSA 中的身份：

```text
card 0: XFMDPV0018 [XFM-DP-V0.0.18]
USB ID: 2207:0001
iflytek XFM-DP-V0.0.18
Capture: S16_LE / 16000 Hz / mono
```

扬声器端身份：

```text
card 1: Device [USB Audio Device]
USB ID: 0d8c:0012
C-Media Electronics Inc. USB Audio Device
Playback only
```

`usbipd list` 中对应关系：

```text
3-1  2207:0001  ADB Interface, Digital_Array_Mic  Attached
2-5  0d8c:0012  USB Audio Device                  Attached
```

多轮 `hardware_snapshot/` 均显示录音端是 `2207:0001 XFM-DP-V0.0.18`。因此可排除：

- 录成 Surface 内置麦克风。
- 把 C-Media 扬声器端当成 M260C 麦克风。
- CH9102 串口或 ADB 接口被误用为音频端。

## 时间线

### 1. 早期可用状态

历史高质量批次：

```text
20260702_154827_core
位置：小房间
格式：16 kHz / 16-bit / mono
样本：001-016
mean_rms=1343.56
mean_peak=10759.69
mean_voiced_pct=36.71
verdict=ok 16/16
```

2026-07-09 19:35 左右，办公室 `1.1m / 0deg / alias_hw00 / 004-008`：

```text
run_id=20260709_193524
mean_rms=1088.00
mean_peak=8658.60
mean_voiced_pct=31.27
verdict=ok 10/10
```

这说明硬件、USB/IP、ALSA 和分析脚本在当天是可以录出正常结果的。

### 2. 小房间 no-enter 被初步怀疑

小房间完整连续录制：

```text
run_id=smallroom_1m_0deg_noenter_20260709_194647
位置：小房间
条件：1.0m / 0deg / 3s / 3s countdown / continuous no-enter / 001-016
mean_rms=967.38
mean_peak=9658.00
mean_voiced_pct=23.17
verdict=ok 8, low_level 8
```

分段结果：

```text
001-004: mean_rms=2372, active_rms=3983
005-016: mean_rms=500,  active_rms=1067
```

听感上 001-004 明显好，005-016 明显变差。最初怀疑 `no-enter` 连续流程导致节奏错位。但进一步看波形和频谱后发现：

- 005-016 没有满幅削波。
- 高频比例没有异常暴涨。
- 有效语音仍大致落在录音窗口内。
- 波形主要表现为整体电平被压低。

因此 `no-enter` 不是充分解释。它最多是诱发或暴露设备状态问题的流程变量。

### 3. 逐条 Enter 与长间隔没有恢复

为了排除 `no-enter`，录制了逐条 Enter 和 8 秒间隔 no-enter。

```text
run_id=smallroom_perenter_full16_20260709_195843
条件：小房间 / 1.0m / 0deg / per_prompt / 001-016
mean_rms=344.06
mean_peak=3879.88
mean_voiced_pct=10.00
verdict=ok 2, low_level 4, mostly_noise_or_silence 10
```

```text
run_id=smallroom_noenter_slow_full16_20260709_200139
条件：小房间 / 1.0m / 0deg / continuous / 8s countdown / 001-016
mean_rms=412.38
mean_peak=4888.88
mean_voiced_pct=9.54
verdict=ok 1, low_level 3, mostly_noise_or_silence 12
```

这两组使 `no-enter` 假设显著变弱：

- 每条按 Enter 仍然低电平。
- 8 秒间隔仍然低电平。
- 设备枚举仍是 M260C。
- 采样格式仍是 `16k/S16_LE/mono`。

此时更像 M260C 或 USB/IP 链路已经进入不良状态。

### 4. 插拔后未恢复，反而近静音

用户拔插设备后录制：

```text
run_id=smallroom_after_reset_perenter_20260709_201209
条件：reset 后 / 小房间 / per_prompt / 001-016
mean_rms=64.31
mean_peak=948.69
mean_voiced_pct=0.42
verdict=mostly_noise_or_silence 16/16
```

快速探针：

```text
run_id=smallroom_after_reset_probe_20260709_201713
条件：reset 后 / 005-008
mean_rms=28.25
mean_peak=557.00
mean_voiced_pct=0.00
verdict=mostly_noise_or_silence 4/4
```

这说明简单 USB 重新枚举不能恢复音质。它也说明异常不是“录了一会儿过热就削波”，因为此时不是过热失真，而是接近无输入。

### 5. 离开小房间后的低电平和无声卡状态

后续 probe：

```text
run_id=i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_201932
条件：已离开小房间，来到大办公室，005-008
mean_rms=117.00
mean_peak=1525.75
mean_voiced_pct=1.67
verdict=mostly_noise_or_silence 4/4
```

```text
run_id=i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_203215
结果：manifest 空，硬件快照显示 no soundcards，lsusb 只剩 root hub
```

这进一步支持 USB/WSL/供电链路不稳定，而不是纯声学问题。

### 6. 插上笔记本电源后恢复，但仍有衰减趋势

用户报告：在把 Surface Pro 7+ 插上电源后，最新一轮终于恢复正常。随后又录三次，RMS 仍出现逐轮衰减趋势；当时笔记本仍在充电，电量约 70%。

对应目录按时间排序：

```text
run_id=i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_203902
mean_rms=884.25
mean_peak=8823.25
mean_voiced_pct=19.50
verdict=ok 1, low_level 3
```

```text
run_id=i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_204304
mean_rms=449.75
mean_peak=5308.75
mean_voiced_pct=8.16
verdict=ok 1, mostly_noise_or_silence 3
```

```text
run_id=i_have_gone_out_of_the_small_room_and_come_to_the_large_office_probe_20260709_204441
mean_rms=333.25
mean_peak=3745.00
mean_voiced_pct=9.00
verdict=low_level 1, mostly_noise_or_silence 3
```

这组结果是供电假设的关键证据：

- 插电前后从 `mean_rms=28-117` 恢复到 `mean_rms=884`。
- 设备没有永久损坏。
- 后续三轮仍衰减，说明供电恢复可能需要时间、稳定电源、线材/Hub 改善，或 M260C 内部状态仍会再次进入低增益。

需要注意：旧的 `run_meta.json` 没有记录 Windows 电池状态和是否接电，因此“插电后恢复”这条证据依赖用户口述和目录时间关联。为解决这一缺口，`capture_audio_hardware_snapshot.sh` 已新增 `windows_power_state.txt` 和 `windows_usbipd_list.txt`，以后每个 run 会保存电量、电源方案和 usbipd 状态。

## 批次汇总

| run_id | 条件 | n | mean RMS | mean peak | voiced % | verdict |
| --- | --- | ---: | ---: | ---: | ---: | --- |
| `20260702_154827_core` | 历史小房间，001-016 | 16 | 1343.56 | 10759.69 | 36.71 | ok 16 |
| `20260709_193524` | 办公室，1.1m/0deg，004-008 x2 | 10 | 1088.00 | 8658.60 | 31.27 | ok 10 |
| `smallroom_1m_0deg_noenter_20260709_194647` | 小房间，no-enter，001-016 | 16 | 967.38 | 9658.00 | 23.17 | ok 8 / low 8 |
| `smallroom_perenter_full16_20260709_195843` | 小房间，逐条 Enter，001-016 | 16 | 344.06 | 3879.88 | 10.00 | ok 2 / low 4 / silence 10 |
| `smallroom_noenter_slow_full16_20260709_200139` | 小房间，no-enter，8s 间隔，001-016 | 16 | 412.38 | 4888.88 | 9.54 | ok 1 / low 3 / silence 12 |
| `smallroom_after_reset_perenter_20260709_201209` | 插拔后，逐条 Enter，001-016 | 16 | 64.31 | 948.69 | 0.42 | silence 16 |
| `smallroom_after_reset_probe_20260709_201713` | 插拔后，005-008 probe | 4 | 28.25 | 557.00 | 0.00 | silence 4 |
| `i_have_gone_out..._20260709_201932` | 大办公室 probe，005-008 | 4 | 117.00 | 1525.75 | 1.67 | silence 4 |
| `i_have_gone_out..._20260709_203215` | probe，硬件快照 no soundcards | 0 | - | - | - | 无 WAV |
| `i_have_gone_out..._20260709_203406` | probe，005-008 | 4 | 28.25 | 451.50 | 0.00 | silence 4 |
| `i_have_gone_out..._20260709_203902` | 插电后疑似恢复，005-008 | 4 | 884.25 | 8823.25 | 19.50 | ok 1 / low 3 |
| `i_have_gone_out..._20260709_204304` | 插电后第二轮，005-008 | 4 | 449.75 | 5308.75 | 8.16 | ok 1 / silence 3 |
| `i_have_gone_out..._20260709_204441` | 插电后第三轮，005-008 | 4 | 333.25 | 3745.00 | 9.00 | low 1 / silence 3 |

## 排除项

已基本排除：

- **Qwen Realtime / VAD 问题**：这些批次是离线 WAV 质量分析，尚未进入 Qwen。
- **采样格式问题**：失败批次多数仍是 `16k/S16_LE/mono`。
- **设备选错问题**：快照显示 capture 是 `2207:0001 XFM-DP-V0.0.18`。
- **扬声器端误用**：`0d8c:0012` 是 C-Media playback 端，不是这些 WAV 的 capture 端。
- **传统削波爆音**：失败样本多数不是峰值贴满 `32768`，而是 RMS 和 voiced_pct 极低。
- **单纯 no-enter 流程问题**：逐条 Enter 和 8s 间隔也失败。
- **单纯房间声学问题**：同一小房间从可用快速衰减到近静音，且插电后在大办公室出现恢复。

仍未完全排除：

- M260C 内部 DSP/AGC 状态机异常。
- Surface USB-A 端口在电池模式下的供电策略或瞬态供电能力不足。
- USB/IP attach 后的 Windows/WSL 电源状态交互。
- 线材、接口接触、Hub 或扬声器同接导致的 VBUS 压降。
- 模块温度与供电状态共同作用。

## 工程结论

1. 以后不能只看 `arecord -l` 或 `lsusb` 成功。M260C 能枚举不代表 UAC 音频前端处于可用增益状态。
2. 每次基线录制必须记录是否插电、电量、电源方案、usbipd 状态、USB 线/Hub/端口。
3. 机器人外场前，应默认使用外接电源或带独立供电的 USB Hub；不要用 Surface 电池模式作为最终验收条件。
4. 出现 `mean_rms < 300` 或 `voiced_pct < 10%` 时，不要先调 VAD；先查供电、线材、Hub、Windows USB 省电、usbipd attach 状态。
5. 发生衰减时，应短样本快速 probe，不要继续录 16 条长矩阵浪费时间。

## 后续确认实验

为把供电假设从“高度可信”提升到“可复现实验结论”，建议用短 probe 做 A/B：

1. **AC 插电稳定组**
   - Surface 保持接电，等待 5 分钟。
   - M260C 和扬声器都 attach。
   - 连续录 `005-008` 三轮。
   - 预期：`mean_rms` 应稳定接近或高于 `800`，不应逐轮掉到 `300` 以下。

2. **电池模式组**
   - 拔掉 Surface 电源，记录电量。
   - 同样录 `005-008`，每 10% 电量或每 10 分钟一轮。
   - 预期：若供电假设成立，电量下降或电池模式下更容易出现 RMS 衰减、无声卡或近静音。

3. **独立供电 Hub 组**
   - Surface 可插电或不插电，但 M260C 通过带独立供电的 USB Hub。
   - 同样录 `005-008` 多轮。
   - 预期：若 Hub 稳定解决，说明主机端口供电/线损是关键变量。

4. **线材与端口组**
   - 固定 AC 插电，只换线材、端口或 Hub。
   - 每次录 `005-008`。
   - 预期：找出稳定组合后写入部署说明。

建议使用短 probe，而不是完整 001-016：

```bash
cd ~/ros
voice_agent_ws/scripts/m260c_record_baseline_calibration.sh \
  --matrix voice_agent_ws/config/baseline_smallroom_noenter_diagnostics.tsv \
  --case smallroom_noenter_005_008_first \
  --run-id power_probe_ac_$(date +%Y%m%d_%H%M%S)
```

## 已更新的快照要求

`voice_agent_ws/scripts/capture_audio_hardware_snapshot.sh` 已增加 Windows 侧快照：

- `windows_power_state.txt`：电池余量、BatteryStatus、当前 Windows 电源方案。
- `windows_usbipd_list.txt`：Windows 侧 usbipd 设备列表和 attach 状态。

以后 `m260c_record_baseline_calibration.sh` 开始录制时会自动调用该脚本，因此新 run 的 `hardware_snapshot/` 会保存这些信息。

如果在 Codex 沙箱中执行，`powershell.exe` 可能因为 vsock 限制失败；这会被记录到文件中但不会中断录音。在用户自己的 WSL 终端中执行时，已验证可正常生成 Windows 电源状态。
