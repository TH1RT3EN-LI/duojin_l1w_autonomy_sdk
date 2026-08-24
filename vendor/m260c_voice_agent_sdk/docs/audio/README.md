# 音频实验与硬件排查

## 摘要

本目录保存仍对当前 M260C 现场部署有价值的音频文档。它们用于判断收音质量、房间声学、供电状态和 USB/IP 链路，而不是作为遥控端功能说明。

## 收音实验

[m260c_audio_experiment_plan.md](m260c_audio_experiment_plan.md) 记录外场收音变量矩阵、批量录音、质量分析和 profile 调整思路。新增实验方法或新的调参路径时，应追加到这里。

## 基线校准

[m260c_baseline_calibration.md](m260c_baseline_calibration.md) 说明受控录制流程、设备别名、窗口长度和房间声学分离方式。需要判断“当前录音质量是否退化”时，先和这里的基线思路对照。

## 供电与 USB 排查

[m260c_power_audio_debug_20260709.md](m260c_power_audio_debug_20260709.md) 保存低电平、近静音、线材、Hub、Windows USB 电源管理和 usbipd 状态排查经验。仍影响当前部署判断的异常复盘可以继续写入这里。

纯历史录音批次清单已经放到 [../archived/audio_records/](../archived/audio_records/)。
