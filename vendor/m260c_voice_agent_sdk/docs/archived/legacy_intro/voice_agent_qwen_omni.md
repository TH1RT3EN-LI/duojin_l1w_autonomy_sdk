# 千问 Omni 与企业级语音助理部署指南

更新时间：2026-07-02  
目标读者：希望理解并亲自部署语音输入、多模态大模型或企业级 voice agent 的开发者。

## 1. 先区分三种路线

千问 Omni 相关能力不要混为一种 API。实际部署时至少要区分三类：

| 路线 | 典型模型/接口 | 适合场景 | 主要特点 |
| --- | --- | --- | --- |
| 请求式 Omni API | `qwen3.5-omni-plus`、`qwen3-omni-flash` | 上传音频、图片、视频后获取回答 | OpenAI-compatible Chat Completions，适合文件分析和非实时交互 |
| 实时 Omni API | `qwen3.5-omni-plus-realtime`、`qwen3.5-omni-flash-realtime` | 浏览器语音助手、机器人对话、实时客服 | WebSocket 或 WebRTC，支持流式音频输入输出、VAD、打断、工具调用 |
| 开源自部署 Qwen3-Omni | `Qwen3-Omni-30B-A3B-Instruct` 等 | 私有化实验、内网部署、模型研究 | 本地 Transformers/vLLM/Docker，硬件要求高，工程复杂度高 |

如果目标是先做出一个可用的语音机器人，优先使用 `Qwen-Omni-Realtime WebSocket`。如果目标是企业客服、金融/医疗等强流程系统，通常用级联式 voice agent 更可靠。

## 2. 千问 Omni API 对调用方的要求

### 2.1 账号、区域与鉴权

调用方需要：

- 阿里云 Model Studio 账号。
- Workspace ID。
- `DASHSCOPE_API_KEY`。
- 明确调用区域：北京和新加坡区域 API Key 不通用，endpoint 也不同。

普通请求式 Omni API 使用 OpenAI-compatible endpoint，例如：

```text
https://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/compatible-mode/v1/chat/completions
```

Realtime WebSocket endpoint 示例：

```text
# 中国北京
wss://dashscope.aliyuncs.com/api-ws/v1/realtime?model=qwen3.5-omni-plus-realtime

# 新加坡
wss://{WorkspaceId}.ap-southeast-1.maas.aliyuncs.com/api-ws/v1/realtime?model=qwen3.5-omni-plus-realtime
```

鉴权方式：

```http
Authorization: Bearer $DASHSCOPE_API_KEY
```

### 2.2 请求式 Qwen-Omni 的基本要求

请求式 Omni 适合“给一段音频/视频/图片，模型分析后回答”。它不是最自然的实时通话接口。

关键要求：

- 可使用 OpenAI SDK、Node.js SDK、Python SDK 或 curl。
- 输入可包含文本、图片、音频、视频。
- 输出支持 `["text"]` 或 `["text", "audio"]`。
- 如果要输出音频，`stream` 必须设为 `true`。
- 音频输出通过流式 chunk 返回 base64 数据。
- 本地文件可用 base64 传入，但官方说明 base64 编码后的字符串需要小于 10 MB。
- 多轮对话里，assistant 消息只能包含文本；user 消息可以包含文本加一种其他模态。

请求式音频输入示意：

```json
{
  "model": "qwen3.5-omni-plus",
  "messages": [
    {
      "role": "user",
      "content": [
        {
          "type": "input_audio",
          "input_audio": {
            "data": "data:;base64,...",
            "format": "mp3"
          }
        },
        {
          "type": "text",
          "text": "这段音频在说什么？"
        }
      ]
    }
  ],
  "modalities": ["text", "audio"],
  "audio": {
    "voice": "Tina",
    "format": "wav"
  },
  "stream": true,
  "stream_options": {
    "include_usage": true
  }
}
```

注意：官方文档已建议从 `Qwen-Omni-Turbo` 迁移到 `Qwen3.5-Omni` 或 `Qwen3-Omni-Flash` 系列。

### 2.3 Qwen-Omni-Realtime 的基本要求

Realtime 适合实时语音助理。它的核心不是“上传文件”，而是持续发送音频流并接收模型的流式文本和音频输出。

传输方式：

- WebSocket：适合服务端、机器人、嵌入式网关，部署简单。
- WebRTC：适合浏览器低延迟语音，内置回声消除和降噪能力，但阿里云文档说明 WebRTC 目前需要 allowlist。

音频格式要求：

- 输入音频：`pcm`，16 kHz PCM audio stream。
- 输出音频：`pcm`，24 kHz PCM audio stream。

会话配置示例：

```json
{
  "event_id": "event_001",
  "type": "session.update",
  "session": {
    "modalities": ["text", "audio"],
    "voice": "Ethan",
    "input_audio_format": "pcm",
    "output_audio_format": "pcm",
    "instructions": "你是一个机器人语音助理。回答要简洁、准确。需要控制机器人动作时先确认意图，再调用工具。",
    "turn_detection": {
      "type": "semantic_vad",
      "threshold": 0.5,
      "silence_duration_ms": 800
    }
  }
}
```

WebSocket 输入输出事件：

| 方向 | 事件 | 用途 |
| --- | --- | --- |
| client -> server | `session.update` | 设置模型、声音、系统提示、VAD、输入输出格式 |
| client -> server | `input_audio_buffer.append` | 发送 base64 编码的 PCM 音频片段 |
| client -> server | `input_audio_buffer.commit` | 手动模式下提交音频，触发模型响应 |
| server -> client | `response.audio_transcript.delta` | 接收模型语音回答对应的文本增量 |
| server -> client | `response.audio.delta` | 接收 base64 编码的流式 PCM 音频 |
| server -> client | `response.audio.done` | 本轮音频生成完成 |

Realtime 限制和注意事项：

- 单个 WebSocket session 最长 120 分钟。
- 模型保留的历史有轮数和音频/视频时长限制。
- Web search 和 tool calling 互斥。
- 建议使用 `semantic_vad`，比简单能量阈值更适合对话。
- 生产环境必须实现重连、超时、心跳、音频队列清理和打断逻辑。

## 3. 企业级 voice agent 的通用开发方法

### 3.1 两种主流架构

#### 架构 A：原生实时语音模型

```text
用户麦克风/电话/机器人麦克风
→ WebRTC 或 WebSocket
→ Realtime speech-to-speech model
→ 工具调用、RAG、业务系统
→ 流式语音输出
→ 扬声器/电话线路
```

优点：

- 延迟低。
- 对话自然。
- 支持打断、插话、语气控制。
- 语音和语言理解在同一模型里，信息损失少。

缺点：

- 可控性和审计性弱于级联架构。
- 成本和供应商绑定更明显。
- 工具调用、合规审计、业务状态管理仍需自己做。

适合：

- 机器人自然对话。
- 智能硬件。
- 低延迟助理。
- 多模态交互，例如语音加摄像头。

#### 架构 B：级联式语音流水线

```text
音频采集
→ AEC/降噪/AGC/VAD
→ Streaming STT
→ LLM/Agent
→ Tool calling/RAG/Workflow
→ Streaming TTS
→ 播放
```

优点：

- 每个组件可替换、可评测、可审计。
- 企业可以保留转写文本、工具调用轨迹和业务决策记录。
- 容易接入质检、人类接管、敏感词、规则引擎。
- 在客服、销售、预约、售后等强流程场景更成熟。

缺点：

- 端到端延迟更高。
- 需要自己处理模型之间的流式衔接。
- 语气、停顿、情绪等声学信息容易在 STT 阶段丢失。

适合：

- 企业客服。
- 呼叫中心。
- 政企流程。
- 医疗、金融、保险、法律等高审计场景。

### 3.2 关键工程模块

一个生产级 voice agent 至少包含这些模块：

| 模块 | 作用 | 成熟做法 |
| --- | --- | --- |
| 音频采集 | 从浏览器、麦克风、机器人或电话获取音频 | WebRTC、PortAudio/PyAudio、ALSA、SIP/RTP |
| 前端 DSP | 提升识别质量 | AEC、NS、AGC、VAD、波束形成 |
| Turn detection | 判断用户何时说完 | server VAD、semantic VAD、端侧按键说话 |
| STT 或 Realtime 输入 | 把语音转文字，或直接送入语音模型 | Streaming STT 或 speech-to-speech model |
| Agent 核心 | 理解意图、规划、调用工具、生成回答 | LLM + function calling + state machine |
| 业务工具 | 查询和执行外部系统动作 | HTTP API、数据库、ROS service/topic、工单系统 |
| RAG/知识库 | 提供企业私有知识 | 向量库、关键词检索、混合检索、引用校验 |
| TTS 或 Realtime 输出 | 生成自然语音 | Streaming TTS 或原生音频输出 |
| 播放与打断 | 播放回答，用户插话时停止 | 音频队列、barge-in、取消当前 response |
| 观测与审计 | 定位问题和满足合规 | transcript、latency trace、tool trace、录音、质检 |
| 安全与接管 | 防误操作和高风险升级 | 权限、二次确认、人工接管、拒答策略 |

### 3.3 常见调用渠道

| 渠道 | 推荐协议 | 说明 |
| --- | --- | --- |
| 浏览器网页 | WebRTC | 低延迟，浏览器自带 AEC/NS，适合用户直接对话 |
| 手机 App | WebRTC 或原生音频 WebSocket | App 可控制音频链路和权限 |
| 服务端机器人 | WebSocket | 机器人端采集音频，服务端转发或直接连接模型 |
| 电话客服 | SIP/RTP + voice agent server | 适合呼入呼出、坐席接管、录音审计 |
| ROS 机器人 | 本地音频节点 + WebSocket/gRPC/HTTP 工具层 | 音频和动作控制分离，动作通过 ROS topic/service/action |
| 内网企业系统 | 私有 WebSocket + 网关 | 统一鉴权、审计、限流和策略 |

## 4. 推荐部署方案

### 4.1 快速 MVP：Qwen-Omni-Realtime WebSocket

目标：在本机或机器人上实现“人说话，模型语音回答”。

最小链路：

```text
麦克风
→ 本地 Python/Node 客户端
→ 16 kHz PCM 分片
→ Qwen-Omni-Realtime WebSocket
→ 接收 response.audio.delta
→ 解码 24 kHz PCM
→ 扬声器播放
```

实施步骤：

1. 开通阿里云 Model Studio，获取 `DASHSCOPE_API_KEY` 和 Workspace ID。
2. 选择模型，例如 `qwen3.5-omni-plus-realtime`。
3. 本地安装 Python 3.10+。
4. 安装依赖：`dashscope`、`websocket-client`、`pyaudio`。
5. 建立 WebSocket 连接并发送 `session.update`。
6. 从麦克风采集 16 kHz 单声道 PCM，每 20 到 40 ms 发送一次。
7. 接收 `response.audio.delta`，base64 解码后按 24 kHz PCM 播放。
8. 用户再次开始说话时，停止当前播放并清空输出队列。
9. 增加工具调用，把业务动作封装成后端函数。
10. 加入日志、异常重连、超时、限流和人工接管。

这个方案适合机器人原型和本地实验。缺点是强依赖云端模型。

### 4.2 企业可靠方案：级联式流水线

目标：构建可审计、可控、可替换的企业 voice agent。

推荐链路：

```text
WebRTC/SIP/Robot Audio
→ Audio Gateway
→ Streaming STT
→ LLM Agent
→ Tools/RAG/Workflow
→ Streaming TTS
→ Audio Gateway
→ User
```

推荐使用框架：

- LiveKit Agents：适合 WebRTC、电话、生产部署、观测和扩展。
- Pipecat：适合用 Python 组合多供应商 STT/LLM/TTS，构建低延迟语音和多模态管线。
- 自研网关：适合 ROS 机器人和内网系统，但需要自己处理更多音频和会话细节。

企业级重点不是“模型能不能说话”，而是：

- 是否能稳定识别用户真实意图。
- 是否能在高风险动作前确认。
- 是否能调用企业系统并处理失败。
- 是否能记录每次对话、工具调用和决策。
- 是否能被测试、回放、评估和审计。
- 是否能在模型不确定时转人工。

### 4.3 私有化路线：开源 Qwen3-Omni

开源 Qwen3-Omni 支持文本、音频、图像、视频输入，并可输出文本和自然语音。官方提供：

- `Qwen3-Omni-30B-A3B-Instruct`：包含 Thinker 和 Talker，支持音频/视频/文本输入，支持文本和音频输出。
- `Qwen3-Omni-30B-A3B-Thinking`：强化推理，输出文本，不用于音频输出。
- `Qwen3-Omni-30B-A3B-Captioner`：面向音频详细 caption。

部署方式：

- Transformers：适合完整能力验证，但 MoE 推理较慢。
- vLLM：适合低延迟和批量推理。
- Docker：官方提供预置镜像，降低环境配置成本。

官方 Docker 示例思路：

```bash
docker run --gpus all --name qwen3-omni \
  -p 8901:80 \
  --shm-size=4gb \
  -it qwenllm/qwen3-omni:3-cu124
```

容器内启动 Web UI 示例：

```bash
python web_demo.py \
  -c Qwen/Qwen3-Omni-30B-A3B-Instruct \
  --server-port 80 \
  --server-name 0.0.0.0
```

私有化部署注意：

- 30B 级 MoE 模型对 GPU 显存和推理框架要求高。
- 如果需要语音输出，Talker 会增加显存占用。
- 如果只是音频理解或转写，可考虑禁用音频输出链路，降低资源压力。
- 自部署并不自动等于实时 voice agent，还需要音频采集、VAD、播放、打断、会话状态、工具调用和网关。
- 没有高显存 GPU 时，先用云端 Realtime API 做产品验证更实际。

## 5. 怎样让 voice agent 具备“智能特征”

语音输入和语音输出只是交互形态。真正的智能来自这些能力：

1. 上下文管理：能记住当前会话目标、用户偏好和前文约束。
2. 工具调用：能查询数据库、日历、订单、设备状态、ROS 控制接口等。
3. 规划能力：能把复杂目标拆成步骤，而不是只回答一句话。
4. 状态机：关键业务流程不能完全交给自由生成，必须有明确状态和转移。
5. RAG：能接入企业私有知识，并在回答中受知识库约束。
6. 异常处理：工具失败、识别不清、用户反悔、网络中断时有恢复策略。
7. 高风险确认：转账、下单、删除、移动机器人等动作必须二次确认。
8. 长期记忆：可记住用户偏好，但要有权限、隐私和删除机制。
9. 评估体系：用真实录音、转写、工具调用轨迹做回放和回归测试。
10. 人类接管：模型无法确定或风险较高时转人工。

## 6. 针对机器人项目的建议落地顺序

如果项目目标是机器人语音交互，推荐按这个顺序推进：

1. 本地音频链路先跑通：麦克风录音、16 kHz PCM、扬声器播放 24 kHz PCM。
2. 接入 Qwen-Omni-Realtime WebSocket，实现一问一答。
3. 加入 VAD 和打断：用户插话时立即停止播放。
4. 把机器人动作封装成工具：例如 `query_pose`、`move_to`、`stop_motion`、`open_gripper`。
5. 对高风险动作加确认：例如“你是要让我移动到桌子旁边吗？”。
6. 记录完整日志：用户音频时间戳、转写、模型回答、工具调用、工具结果。
7. 把常用问题和设备说明接入 RAG。
8. 做离线回放测试：用固定音频集验证识别、决策和动作结果。
9. 再考虑私有化部署 Qwen3-Omni 或拆成级联式流水线。

## 7. 资料来源

- Alibaba Cloud Model Studio: Qwen-Omni  
  https://www.alibabacloud.com/help/en/model-studio/qwen-omni

- Alibaba Cloud Model Studio: Qwen-Omni-Realtime  
  https://www.alibabacloud.com/help/en/model-studio/realtime

- QwenLM/Qwen3-Omni GitHub  
  https://github.com/QwenLM/Qwen3-Omni

- OpenAI Realtime and Audio  
  https://developers.openai.com/api/docs/guides/realtime

- OpenAI Voice Agents  
  https://developers.openai.com/api/docs/guides/voice-agents

- LiveKit Agents  
  https://docs.livekit.io/agents/

- Pipecat Introduction  
  https://docs.pipecat.ai/overview/introduction
