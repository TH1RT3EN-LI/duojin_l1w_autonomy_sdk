# 架构文档入口

## 摘要

本目录保存仍用于理解和修改当前系统的架构文档。它回答四个问题：机器狗语音模块现在要完成什么，哪些职责属于机器人侧，哪些能力已经有证据，哪些判断只是阶段性过程记录。

## 当前状态

[current_status.md](current_status.md) 是新读者的第一入口。它把导览遥控、对话模式、RAG、工控机部署和仍缺的 live dialogue 证据收束为当前结论。

[engineering_spec.md](engineering_spec.md) 是系统边界和验收口径的主文档。凡是修改音频链路、Qwen Realtime、动作 FSM、真实机器狗 adapter 或工程完成标准，都应先更新这里。

## 完成度判断

[completion_gates.md](completion_gates.md) 用需求和证据对应关系防止过早宣布完成。它适合在验收报告、硬件记录或真实机器狗桥接证据新增后更新。

## 方案演化

[voice_agent_plan.md](voice_agent_plan.md) 保留第一版轻量 voice agent 方案，作为架构基线。

[voice_module_assessment_20260730.md](voice_module_assessment_20260730.md) 是过程性评估记录，包含导览遥控后端、Android/CLI/Web 入口和 live dialogue 缺口的阶段判断。它不是正式入口，但仍属于当前架构演化资料，因此保留在本目录。
