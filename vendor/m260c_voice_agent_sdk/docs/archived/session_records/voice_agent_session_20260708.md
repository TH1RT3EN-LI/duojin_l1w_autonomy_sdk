# M260C Voice Agent 2026-07-08 调试复盘

## 结论

本轮调试最终跑通了 M260C 麦克风、配套 USB 扬声器、WSL ALSA、Qwen Realtime WebSocket 和本地播放的完整语音对话闭环。最终状态是：用户可以连续提问，模型能够按当前语音内容精准回应，没有再出现明显的错轮、漏播或回答滞后。

最关键的最后一轮改进是 Qwen Realtime 流状态机修正：

- 手动切段模式下，`session.update` 必须显式发送 `"turn_detection": null`，否则服务端仍可能保留自动 VAD。
- 客户端不能在 `response.audio.done` 后立即返回，必须继续接收到 `response.output_item.done` 或 `response.done`，并排空响应尾事件。
- 否则下一轮会先读到上一轮残留事件，表现为“模型一直在回答前面说过的话”、空轮次、`buffer too small, or have no audio`。

修正后，每个本地 VAD turn 与一个 Qwen response 重新对齐，这是本轮调试中对实际对话质量影响最大的改动。

## 起始反馈

用户最初需要一次完整测试：麦克风接收声音，Qwen 生成音频，扬声器播放并形成可对话闭环。随后连续反馈了几个实际问题：

- `arecord -l`、`aplay -l` 在 WSL 中没有结果，需要同时做好 Windows usbipd 和 WSL ALSA 准备。
- M260C 不是只有麦克风，配套扬声器也占用一个 USB 端口；完整对话和回声消除验证必须同时接入采集端和播放端。
- Windows 主机拔插 USB 后 busid 会变，脚本不能依赖固定编号，必须按 VID:PID 和描述自动识别。
- `usbipd attach` 扬声器时可能遇到 `Device busy`，需要支持释放 Windows Audio 后再 attach。
- live agent 早期常出现 `Error committing input audio buffer: buffer too small, or have no audio`。
- 日志中大量 `input_transcript` 为空，用户怀疑很多指令没有被吸收。
- 某些 turn 的录音很炸或只是噪声，质量明显不如此前离线样本。
- 后期 VAD 裁剪已经准确，但日志显示模型有回复却没有全部播放。
- 最后一轮出现模型似乎按旧问题依次回应，怀疑流式推送或接收逻辑错位。

## USB 与 WSL 音频链路

新增了 Windows PowerShell 侧自动识别脚本：

- `voice_agent_ws/scripts/m260c_usbipd_auto_attach.ps1`

脚本按设备特征识别端点，不依赖固定 busid：

- 麦克风端：`2207:0001`，描述通常含 `Digital_Array_Mic` 或 `XFM-DP`。
- 扬声器端：`0d8c:0012`，描述通常含 `USB Audio Device`。
- 可选串口端：`1a86:55d4`，用于后续串口控制和事件。

对应新增 WSL 准备脚本：

- `voice_agent_ws/scripts/m260c_wsl_audio_prepare.sh`

它负责从 WSL 调用 PowerShell attach，等待 `arecord -l` 和 `aplay -l` 可见，检测 ALSA 设备，更新 `voice_agent_ws/config/audio.json`，录制探测 WAV，并播放提示音。用户实测后确认 WSL 已能播放提示音并正确录制声音。

### USB/IP 细节补充

本轮 USB/IP 调试中还有几条容易再次踩坑的细节，已在 `docs/archived/session_records/voice_agent_session_coverage_20260708_09.md` 集中索引：

- `Shared` 不是 `Attached`。设备仅 `Shared` 时，WSL 里 `arecord -l`、`aplay -l` 没结果是正常的。
- `0d8c:0012 USB Audio Device` 不是 M260C 麦克风输入，但它是配套扬声器播放端；完整语音闭环和回声消除验证需要它。
- `usbipd attach` 扬声器如果报 `Device busy`，优先用 `--release-windows-audio` 临时释放 Windows Audio。
- `-Verify` 必须和 PowerShell 脚本命令写在同一行，不能在脚本结束后单独输入。
- 第一次运行 `m260c_wsl_audio_prepare.sh --elevate --release-windows-audio` 可能只完成 Windows 侧 attach；如果输出只到 `Attach complete`，再运行一次通常会进入 WSL 侧 probe。
- `--force-reset-usb` 不是默认修复手段。后续观察到它在某些状态下会让恢复更差，应先查供电、线材、Hub、Windows Audio 占用和 usbipd 状态。

## Qwen 模型与凭据

根据本机 `api_key` 中可用模型名，默认模型切到中间快照版本：

- `qwen3.5-omni-flash-realtime-2026-03-15`

配置保留候选列表，方便在 flash realtime 的不同日期版本之间切换，避免一直消耗默认最新 alias。

新增 `--qwen-wav` 测试入口，可把已经保存的 WAV 直接送入 Qwen Realtime，不重新打开麦克风。这用于区分“采集/VAD 问题”和“Qwen 协议/模型问题”。

## 录音质量实验

为避免靠听感猜测，新增了两类工具：

- `voice_agent_ws/scripts/analyze_audio_quality.py`
- `voice_agent_ws/scripts/m260c_record_quality_batch.sh`

分析指标包括：

- `duration_s`
- `rms`
- `peak`
- `clip_pct`
- `voiced_pct`
- `noise_floor_rms`
- `voiced_median_rms`
- `snr_db_est`
- `verdict`

第一次新批量录音 `voice_agent_ws/recordings/quality_batch/20260708_183004` 的均值为：

```text
duration_s: 4.00
rms: 376.00
peak: 5164.31
clip_pct: 0.00
voiced_pct: 10.88
snr_db_est: 23.48
verdict: 1 ok / 7 low_level / 8 mostly_noise_or_silence
```

旧高质量样本 `m260c_offline_dev/recordings/command_samples/20260702_154827_core` 的均值为：

```text
duration_s: 3.00
rms: 1343.56
peak: 10759.69
clip_pct: 0.00
voiced_pct: 36.71
verdict: 16 ok
```

对比后判断：新批次主要不是削波，而是有效人声占比太低、整体电平偏低。后来把新批量脚本改成更接近旧环境：

- 录音窗口从 4 秒改为 3 秒。
- 每句前增加 3 秒倒计时。
- 默认仍读取当前 `audio.json` 中的 ALSA 设备，也允许显式指定 `--device hw:0,0`。

用户随后复测得到：

```text
duration_s: mean=3.00
rms: mean=1094.12
peak: mean=11153.81
clip_pct: mean=0.00
voiced_pct: mean=34.29
snr_db_est: mean=28.25
```

这证明固定 `arecord` 链路已经基本复现旧高质量环境，M260C、usbipd、WSL ALSA 和采集硬件本身没有明显损坏。后续问题应集中在 live agent 的连续采集、VAD、播放回灌和 Qwen 流处理。

## VAD 与播放回灌

早期 live agent 容易被短噪声或播放尾音触发，导致无效 turn 被送入 Qwen。为此做了几项改动：

- `audio.py` 增加后台 `BufferedFrameSource`，持续读取 ALSA，降低 Qwen 网络等待期间的 `arecord overrun`。
- `vad.py` 增加 `speech_start_ms`，live 配置设为 120 ms，要求连续多帧过阈值才进入讲话段。
- `audio.json` 增加 `min_turn_rms`、`min_turn_ms`、`min_voiced_pct`，低质量 turn 本地跳过，只写日志。
- 播放模型回复后清空采集缓冲，并在 `post_playback_drain_ms=300` 后再次清空，减少扬声器尾音进入下一轮。

这轮调整后，用户观察到录音裁剪已经明显改善，端点准确位于语音开始和结束。

## 空 transcript 与播放门控

曾经加入过一条保护：Qwen 返回空 `input_transcript` 时不播放助手回复。这个逻辑来自当时的现象：

- 多个 turn 的录音是噪声或非人声。
- Qwen 对空 transcript 有时会回复“你好”等泛化话术。
- 扬声器播放又可能被麦克风采到，造成自激循环。

但后续日志证明该逻辑过强：Qwen 有时不给 `input_transcript`，却已经生成了有效 `assistant_text` 和音频。例如某些 turn 中：

```text
input_transcript: ""
assistant_text: "是的，我能听到。请问有什么需要我协助的吗？"
```

因此播放门控改为：

- 只有当 `assistant_text` 为空且没有 `audio_pcm` 时才跳过播放。
- 如果 `input_transcript` 为空但有助手内容，仍然播放，并记录诊断。

这解决了“日志里有回应，但实际没播放”的问题。

## 最后一轮关键修正：Realtime 流状态机

用户最后反馈：已经能播放，但模型似乎总是在按前面的语音依次回应，例如先问“你是谁”，后来多次说“用法语介绍一下自己”，模型却仍像在回答旧问题。

检查最新日志 `voice_agent_ws/logs/voice_agent/20260708_185458/session.jsonl` 后发现两个强证据。

第一，Qwen 服务端仍在自动切段：

```text
input_audio_buffer.speech_started
input_audio_buffer.speech_stopped
input_audio_buffer.committed
```

这说明旧代码虽然配置了 `manual_turn_detection=true`，但 `session.update` 只是省略了 `turn_detection` 字段，并没有显式关闭服务端 VAD。服务端可能自动 commit，本地又手动 commit，同一段音频就可能被提交两次，进而出现：

```text
Error committing input audio buffer: buffer too small, or have no audio.
```

第二，某些空 turn 的事件只有：

```text
response.output_item.done
```

这说明上一轮的响应尾事件残留到了下一轮。旧代码在 `response.audio.done` 且已经有文本时就返回，没有继续等 `response.output_item.done` 或 `response.done`。下一轮开始时先读到上一轮的尾巴，于是轮次错位。

最终修正：

- `qwen_realtime.py` 在手动切段模式下显式发送：

```json
"turn_detection": null
```

- `send_audio_turn()` 每轮发送前先短暂排空 pending events。
- `receive_response()` 不再在 `response.audio.done` 后立即返回；它等待 `response.done`，或至少收齐 `response.audio.done` 与 `response.output_item.done` 后继续 drain 响应尾部。
- `runner.py` 记录 `qwen_event_types` 和 `qwen_drained_event_count`，用于验证是否仍有残留事件。
- 新增 `test_qwen_realtime.py`，用 fake websocket 固定这两个行为。

用户复测后反馈：这次调整极为有效，已经可以与模型进行完整精准的对话，没有遇到差错。

## 当前验证命令

代码级回归：

```bash
PYTHONPATH=voice_agent_ws/src/m260c_voice_agent python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests
python3 -m py_compile voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/qwen_realtime.py voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/runner.py voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/vad.py
python3 -m json.tool voice_agent_ws/config/audio.json
git diff --check
```

固定录音质量基线：

```bash
voice_agent_ws/scripts/m260c_record_quality_batch.sh --device hw:0,0 --duration 3 --countdown 3 --repeats 3
```

完整实时对话：

```bash
voice_agent_ws/scripts/run_voice_agent.sh --audio-source alsa
```

## 当前经验

- 先复现旧高质量 `arecord` 基线，再调 live agent。否则采集、电平、VAD、播放回灌和 Qwen 协议问题会混在一起。
- M260C 完整语音闭环必须同时关注麦克风和扬声器，只有 capture-only 不足以验证回声和自播报干扰。
- 对 Realtime WebSocket，必须明确区分“本地手动切段”和“服务端自动 VAD”。只是不发送配置不等于关闭配置。
- 流式响应不能只看音频 done；尾事件如果不消费，会直接污染下一轮。
- `input_transcript` 不能作为是否播放的唯一依据。应以本地音频质量门控和助手内容是否存在为准。
