# 验收与测试文档

## 摘要

本目录保存当前控制面和完整功能验收的主要文档。这里既有正式契约，也有人工验收和硬件记录；它们共同说明系统现在能证明什么，还缺什么。

## 控制面契约

[voice_control_http_api_20260801.md](voice_control_http_api_20260801.md) 描述 Android、CLI 和 7447 Web 共用的 HTTP 控制 API。字段或行为变化时，应先更新机器可读的 [voice_control_http_api_contract_20260801.json](voice_control_http_api_contract_20260801.json)，再同步说明文档和验收脚本。

## 全流程验收

[voice_control_full_flow_plan_20260801.md](voice_control_full_flow_plan_20260801.md) 是当前验收入口。它覆盖 dry-run、网络、CLI、导览播放、对话模式、互斥和停止逻辑。

需要人工对着 M260C 说话时，使用 [voice_control_manual_dialogue_test_20260801.md](voice_control_manual_dialogue_test_20260801.md)。该流程用于补齐 HTTP 启动 live dialogue 的证据。

## 过程记录

[voice_control_real_hardware_record_20260801.md](voice_control_real_hardware_record_20260801.md) 和 [voice_control_verification_status_20260801.md](voice_control_verification_status_20260801.md) 保留硬件可见性、导览播放和阶段缺口。它们不是新的操作入口，但对排查现场状态很有价值。

[unit_test_inventory_20260801.md](unit_test_inventory_20260801.md) 记录单元测试覆盖范围。新增共享行为或控制面契约时，应同步更新这里。
