# M260C 现场内容配置整理（2026-08-03）

## 摘要

本次整理确认当前主任务是：WSL/机器人侧作为语音模块主机，负责本地导览语音播放、M260C 麦克风采集、Qwen Omni Realtime 对话、RAG 检索和日志；同网段 Windows/Android 等遥控端只负责通过 HTTP 发起“播放某景点导览”“停止导览”“开启/关闭对话模式”等控制命令。为了让景点文字、导览音频和 RAG 知识库便于在 WSL 与真实工控机之间更新，新增现场维护目录 `voice_agent_ws/site_content/`，把人工要改的内容集中到这里；`voice_agent_ws/config/` 保留模型、声卡、动作、安全策略等工程配置。

## 主任务比对

用户当前描述与既有文档、实现一致：

- 机器狗用于伴随导览，而不是只跑单次语音 demo。
- 固定景点介绍由遥控端触发，机器人/WSL 侧播放本地 WAV 文件。
- 对话模式同样由遥控端启动，机器人/WSL 侧用 M260C 或 TCP 音频源接入 Qwen Omni Realtime。
- 对话需要本地 RAG 知识库；知识库内容尚需人工按景点和公园资料编写。
- 语音识别唤醒/命令打开对话模式仍未作为当前遥控主流程实现。

当前控制边界仍是：遥控端不采集、不上传、不播放、不运行 Qwen；音频采集、导览播放、Qwen、RAG、VAD、动作安全和日志都在 WSL/机器人侧。

## 收拢后的现场维护目录

人工编写景点文字、维护导览音频、编写 RAG 知识库时，优先只进入：

```text
voice_agent_ws/site_content/
  README.md
  guide_scenes.json
  guide_audio/
    README.md
    entrance.wav
    main_exhibit.wav
    closing.wav
  knowledge/
    m260c_voice_agent.md
```

说明：

- `guide_scenes.json`：导览景点注册表。字段包括 `id/title/description/text/audio_file/duration_s/tags`。遥控端 `/guide/scenes` 读取这里的 scene 列表；`/guide/play` 用 `scene_id` 播放对应 WAV。
- `guide_audio/`：导览 WAV 文件实际存放处。`guide_scenes.json` 中的 `audio_file` 使用相对 `voice_agent_ws/` 的路径，例如 `site_content/guide_audio/entrance.wav`。
- `knowledge/`：RAG Markdown 知识库。每个景点、展区、公园规则、常见问答都可以拆成独立 `.md` 文件或子目录。

## 仍保留在工程配置目录的文件

`voice_agent_ws/config/` 现在定位为工程配置区，不作为日常景点文案入口：

- `audio.json`：M260C/WSL 采集设备、播放设备、采样率、VAD、播放后 drain 等机器人侧音频参数。
- `model.json`：Qwen Omni Realtime 模型、语音、超时、重连和手动 turn detection 配置。
- `knowledge.json`：RAG 索引参数，当前 `knowledge_dir` 指向 `site_content/knowledge`。
- `actions.json` / `actions.handoff.example.json`：动作白名单、确认边界和 mock/jsonl handoff adapter。
- `action_bridge.example.json`：真实机器狗 SDK/API wrapper 的命令桥接模板。
- `policies.md`：每轮注入 Qwen 的固定安全和输出策略。
- `vision.json`：按需图片输入的本地快照配置，当前默认禁用。
- `audio_profiles.json`、`recording_experiments.tsv`、`baseline_*.tsv`：音频实验和现场 profile 配置。

结论：完成主任务必需的“可运营内容”已经集中在 `site_content/`；完成运行所需的“工程参数”仍集中在 `config/`，没有散落到 Android/Windows 遥控端。

## 更新流程

新增或修改景点导览：

1. 在 `voice_agent_ws/site_content/guide_scenes.json` 增加或修改 scene。
2. 把对应 WAV 放到 `voice_agent_ws/site_content/guide_audio/`。
3. 确认 `audio_file` 路径相对 `voice_agent_ws/` 可解析。
4. 运行控制服务后访问 `GET /guide/scenes`，检查 `audio_ready=true`。

新增或修改 RAG 知识：

1. 在 `voice_agent_ws/site_content/knowledge/` 新增或修改 Markdown。
2. 运行 `voice_agent_ws/scripts/rebuild_knowledge_index.sh` 重建 SQLite FTS5 索引。
3. 用 `voice_agent_ws/scripts/run_voice_agent.sh --dry-run --text "..." --print-prompt` 检查检索片段是否进入 prompt。

生成测试导览音频：

```powershell
powershell -ExecutionPolicy Bypass -File .\scripts\generate_guide_audio_sapi.ps1 -Workspace . -VoiceName "Microsoft Huihui Desktop" -Overwrite
```

该脚本现在优先读取 `site_content/guide_scenes.json`，找不到时才回退到旧的 `config/guide_scenes.json`。

## 兼容性与注意事项

- HTTP 服务默认读取 `voice_agent_ws/site_content/guide_scenes.json`；如果该文件不存在，会回退到旧的 `voice_agent_ws/config/guide_scenes.json`。
- `--guide-config` 仍可显式指定旧文件或新文件；相对路径可写 `guide_scenes.json` 或 `site_content/guide_scenes.json`。
- WAV/PCM 运行数据被 `.gitignore` 忽略。真实部署到工控机时，需要把 `site_content/guide_audio/` 下的实际音频文件随现场内容一起同步。
- RAG 索引文件 `voice_agent_ws/.cache/knowledge.sqlite` 是生成物；更新 Markdown 后重新构建即可，不需要手工编辑 SQLite。
- 遥控端继续通过 HTTP API 控制，不需要维护这些内容文件。

## 本轮验证

2026-08-03 已验证：

- `GuideSceneRegistry` 默认解析到 `voice_agent_ws/site_content/guide_scenes.json`。
- `/guide/scenes` 后端列表返回 3 个 scene，且当前 3 个示例 WAV 均为 `audio_ready=true`。
- `voice_agent_ws/config/knowledge.json` 已指向 `site_content/knowledge`，`scripts/rebuild_knowledge_index.sh` 可成功重建索引。
- `python3 -m unittest discover -s voice_agent_ws/src/m260c_voice_agent/tests` 通过 114 个单元测试。
- `scripts/generate_control_service_acceptance_report.sh --embedded-http` 在允许本机绑定 `127.0.0.1` 临时端口后通过，证明 dry-run HTTP 控制服务、导览/对话互斥和 stop-all 流程可用。
- `python3 -m m260c_voice_agent.doctor --workspace voice_agent_ws --repo-root . --skip-hardware` 无 fail；当前仅有预期 warning：视觉默认禁用、WSL 中 `usbipd` 不可见。
