# 运行部署与现场内容

## 摘要

本目录保存现场执行最需要的文档。它关注两件事：如何把 WSL 上的开发副本部署到机器人工控机，以及如何维护导览音频、景点注册表和 RAG Markdown。

## 工控机部署

[robot_industrial_pc_deployment_20260803.md](robot_industrial_pc_deployment_20260803.md) 是当前部署入口。它记录了 WSL 代表机器人侧工控机、同网段 Windows 代表遥控机的开发假设，也记录了当前选择 SSH 加 rsync 的原因、部署目录边界、初始化步骤和验收顺序。

当远端账号、目标目录、同步排除规则、服务启动方式或现场验收顺序变化时，优先更新这篇文档。

## 现场内容维护

[voice_agent_site_content_20260803.md](voice_agent_site_content_20260803.md) 解释 `voice_agent_ws/site_content/` 的职责。景点导览 WAV、`guide_scenes.json` 和 RAG Markdown 都属于现场内容，不应散落到 `config/` 或运行日志目录。

当新增景点、替换讲解音频、调整 RAG 知识库组织方式时，更新这篇文档。
