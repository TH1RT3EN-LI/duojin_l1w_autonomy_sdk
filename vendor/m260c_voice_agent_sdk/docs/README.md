# M260C 文档总览

## 摘要

这套文档服务于一个具体系统：机器狗携带 M260C 型号麦克风语音模块，在导览场景中接受遥控指令播放指定景点介绍，也能在遥控开启对话模式后，基于景点和公园知识库与人对话。语音识别唤醒尚未实现，因此 Android、CLI 和 7447 Web 页面现在都只是遥控与状态入口；麦克风采集、扬声器播放、Qwen Realtime、本地 RAG、动作安全和日志仍在 WSL 或机器人工控机侧运行。

当前文档已经按维护目的重组。正式入口负责解释“现在系统是什么”；过程记录保留在所属主题目录里，帮助后来者理解为什么走到当前方案；`archived/` 只放绝对过时或一次性追溯资料。

## 先理解当前系统

从 [architecture/current_status.md](architecture/current_status.md) 开始。它把当前产品形态、已证明能力、未完成 gate 和下一步阅读位置收束到一处。

需要修改系统边界、动作安全、音频职责或验收口径时，再读 [architecture/engineering_spec.md](architecture/engineering_spec.md)。它是目前最完整的工程规格。若要判断某项能力能否宣称完成，使用 [architecture/completion_gates.md](architecture/completion_gates.md) 对照证据。

## 部署到工控机或维护现场内容

把 WSL 开发副本同步到机器人工控机时，入口是 [operations/robot_industrial_pc_deployment_20260803.md](operations/robot_industrial_pc_deployment_20260803.md)。它记录了为什么当前选择 SSH 加 rsync，而不是立即切到 Git 自动拉取，以及哪些目录应部署、哪些运行产物应排除。

导览音频、景点注册表和 RAG Markdown 的维护入口是 [operations/voice_agent_site_content_20260803.md](operations/voice_agent_site_content_20260803.md)。这些内容属于现场可编辑资产，不应混入工程配置。

## 验收一次功能

控制面的接口契约在 [test/voice_control_http_api_20260801.md](test/voice_control_http_api_20260801.md)，机器可读版本是 [test/voice_control_http_api_contract_20260801.json](test/voice_control_http_api_contract_20260801.json)。完整验收从 [test/voice_control_full_flow_plan_20260801.md](test/voice_control_full_flow_plan_20260801.md) 开始，它覆盖导览播放、对话模式互斥、停止、日志和证据要求。

需要人工配合 M260C 对话时，使用 [test/voice_control_manual_dialogue_test_20260801.md](test/voice_control_manual_dialogue_test_20260801.md)。已有硬件可见性、导览播放和阶段状态记录仍留在 `test/`，用于回看现场问题。

## 维护遥控端

快速在同网段浏览器验证遥控能力时，先看 [android/20260803_web_remote_entry.md](android/20260803_web_remote_entry.md)。需要继续 Android APK 时，再看 [android/20260801_android_remote_entry.md](android/20260801_android_remote_entry.md) 和对应的构建、真机、非真机记录。

遥控端的边界保持不变：它只调用 HTTP 控制服务，不采集、不上传、不播放音频。

## 排查音频硬件

M260C 收音、供电、USB/IP、基线录音和房间声学相关内容集中在 [audio/README.md](audio/README.md)。这些文档仍对当前部署有价值，所以保留在当前目录；只有纯历史批次清单进入归档。

## 查阅归档

[archived/README.md](archived/README.md) 说明哪些资料已经不适合作为当前入口。归档资料可用于追溯早期离线 SDK、旧会话和一次性提交整理，但新的流程、新的结论和新的现场证据应写回当前主题目录。

## 文档维护原则

入口文档要先回答读者的问题，再给出链接。不要把入口写成“目录名 + 一串顿号枚举”的形式；如果一个条目需要列出三件以上事务，就应拆成更具体的标题或段落。

过程性文字默认保留在所属主题目录，因为开发需要反馈链路和决策背景。只有已经绝对过时、不会再作为当前工程参考的材料，才移动到 `archived/`。

每篇重要文档开头都应有摘要。摘要说明本文维护的对象、当前结论和适用边界，后文再展开细节。
