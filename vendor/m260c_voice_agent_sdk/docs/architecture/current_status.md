# M260C 语音模块当前状态

## 摘要

当前系统是一套机器人侧语音后端加遥控端控制入口。机器狗在导览任务中可以由遥控端触发特定景点讲解音频，也可以由遥控端开启对话模式后，基于景点和公园知识库进行 RAG 对话。语音识别唤醒尚未实现，所以“打开对话模式”仍由遥控完成。

WSL 现在代表机器人侧工控机环境，同网段 Windows 或其他设备代表遥控机。部署到真实工控机的当前推荐路径是 SSH 加 rsync，把可部署代码和现场内容从 WSL 同步到远端，再在远端按同一套脚本验收。

## 当前产品形态

机器人侧负责所有音频与智能能力：M260C 麦克风采集、USB 扬声器播放、本地 VAD、Qwen Realtime、RAG 检索、动作安全、日志和验收报告。

遥控侧只负责控制与状态查看。Android APK、CLI 客户端和 7447 Web 页面共用 HTTP 控制面，不处理音频，也不直接持有 Qwen 对话链路。

## 已经收束的工程选择

导览内容集中在 `voice_agent_ws/site_content/`。`guide_scenes.json` 注册景点，`guide_audio/` 保存讲解 WAV，`knowledge/` 保存用于 RAG 的 Markdown。

工程配置仍集中在 `voice_agent_ws/config/`。现场内容和工程配置分开，是为了让景点维护不影响音频、模型、动作和安全边界。

部署优先使用 `voice_agent_ws/scripts/deploy_robot_sync.sh`。这个方案最适合当前 Codex 开发体验：本地继续编辑和测试，远端工控机只接收明确可部署范围；需要时仍可通过 SSH 长会话检查远端状态。

## 仍不能宣称完成的部分

导览播放和 HTTP 控制面已有较完整的离线与局部证据。当前仍需要补齐的关键证据是由 HTTP 启动的 live dialogue、多轮真实 M260C 对话质量、以及未来真实机器狗动作 bridge 的物理执行回执。

因此，判断完成度时不要只看代码是否存在。应以 [completion_gates.md](completion_gates.md) 和最新验收报告为准。

## 修改入口

修改系统边界、动作安全、音频职责或验收口径时，更新 [engineering_spec.md](engineering_spec.md)。

部署远端机器人工控机时，更新 [../operations/robot_industrial_pc_deployment_20260803.md](../operations/robot_industrial_pc_deployment_20260803.md)。

维护景点讲解和 RAG 内容时，更新 [../operations/voice_agent_site_content_20260803.md](../operations/voice_agent_site_content_20260803.md)。

补充控制面验收或人工对话证据时，更新 [../test/voice_control_full_flow_plan_20260801.md](../test/voice_control_full_flow_plan_20260801.md) 以及对应记录。
