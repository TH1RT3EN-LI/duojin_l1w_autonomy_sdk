# M260C 机器狗语音交互第一版计划

## 摘要

本文保留第一版轻量 voice agent 的架构计划。它是过程性架构基线，说明为什么项目选择独立 Python/ROS2 工作区、Qwen Realtime、本地 VAD 和动作 FSM，而不是引入更重的语音框架。

## 目标

第一版采用自研轻量 ROS2 voice agent，直接接入 Qwen Realtime WebSocket，不引入 Pipecat。目标是先跑通持续收音、指令边界识别、文本/语音/按需图片输入、音频回应、动作意图确认、完整文字日志，并让代码可复制到其他 Ubuntu 22.04/ROS2 Humble 环境。

## 架构

```text
ALSA 麦克风或 Windows TCP bridge
  -> 16 kHz S16LE mono frame
  -> 本地 VAD 切段
  -> Qwen Realtime WebSocket
  -> 文本/音频响应
  -> 本地动作 FSM
  -> mock dog adapter 或后续真实机器狗 adapter
```

图片输入采用按需快照：用户语音提到“看一下/这是什么/拍一张”等视觉请求，或 ROS2 侧设置 `/voice_agent/include_image_once=true` 时，只发送一张图片。

## 目录

- `voice_agent_ws/src/m260c_voice_agent/`: ROS2 Python 包和可独立运行的 Python 模块。
- `voice_agent_ws/config/`: 模型、音频、动作白名单、策略、知识库索引参数和视觉参数等工程配置。
- `voice_agent_ws/site_content/`: 现场可维护内容，包括导览景点注册表、导览 WAV 和手工维护的 Markdown 知识库。
- `voice_agent_ws/scripts/`: Ubuntu 安装、运行、知识库构建、Windows/WSL 麦克风桥接脚本。
- `voice_agent_ws/logs/`: 运行时 JSONL、WAV、图片引用输出目录，不提交。
- `api_key.example`: 本机 `api_key` 私有凭据模板。

## 凭据

加载顺序：

1. 环境变量 `DASHSCOPE_API_KEY`、`DASHSCOPE_WORKSPACE_ID`、`DASHSCOPE_REGION`。
2. 仓库根目录 `api_key`。
3. 如果仍缺少 `DASHSCOPE_API_KEY`，程序给出明确错误并退出。

`api_key` 必须保留在本机，已经加入 `.gitignore`。

## 音频

- 输入统一为 16 kHz、16-bit、mono PCM，20 ms frame。
- M260C 回插后默认 ALSA 设备为 `hw:CARD=L6Microphone,DEV=0`。
- M260C 不在本机时，可用 Windows PowerShell bridge 把 Windows 麦克风 PCM 送到 WSL TCP 端口。
- 本地 VAD：500 ms pre-roll、800 ms 静音结束、最长 15 秒。
- Qwen Realtime 输出音频按 24 kHz PCM 播放。

## 动作安全

模型只能提出结构化动作意图，不能直接控制机器狗。本地 FSM 负责：

- 白名单检查。
- 参数范围校验。
- 二次确认。
- 超时或否定后清除旧动作。
- `stop` 作为唯一允许直执行的低风险动作。

第一版真实机器狗接口未知，因此默认执行到 mock adapter。外部契约固定为：

- `/voice_agent/action_intent`: JSON 字符串 topic。
- `/voice_agent/action_result`: JSON 字符串 topic。
- Python 内部 adapter 接口：`execute(ActionIntent) -> ActionResult`。

## 日志

每次运行创建 `logs/voice_agent/YYYYMMDD_HHMMSS/session.jsonl`，每轮记录：

- `turn_id`
- `timestamp`
- `input_transcript`
- `assistant_text`
- `audio_file`
- `image_file`
- `policy_hash`
- `knowledge_refs`
- `tool_call`
- `action_confirmed`
- `action_result`
- `error`

用户语音保存为 WAV，图片只保存路径，JSONL 不内嵌大文件。

## 测试

本地无硬件时先跑：

```bash
python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests
voice_agent_ws/scripts/run_voice_agent.sh --dry-run --text "停止"
```

有 ROS2 Humble 时再跑：

```bash
cd voice_agent_ws
colcon build --symlink-install
source install/setup.bash
ros2 run m260c_voice_agent m260c_voice_ros_node
```
