# DPilot 机械臂手动启动与夹爪接入

2026-11-21：RK3588 部署 `dpilot-a1z-start-broker.service`，只读检查 USB-CAN（VID:PID `a8fa:8598`）数量和 `a1z-controller.service` 状态。此检测只能证明适配器被识别，不能证明机械臂或夹爪已接通。检测本身不会启动机械臂；控制服务保持 disabled，用户在 DPilot 机械臂页确认并点击启动后，才通过受限通道调用官方启动服务。

官方服务使用 `/home/firefly/a1z-handover/start-controller.sh`，启动时二次检查 USB-CAN 与接口权限，再执行 `python3 tools/a1zctl serve --can 0 --with-gripper`。启动会使能六轴并驱动夹爪初始化张开，服务进入 active 也不等于机械臂已就绪；夹爪操作仍需新鲜反馈。不能在未装 G1Z 或不允许张开夹爪时使用当前启动参数。旧的 USB-CAN 修复只做过离线验证，实机流程见 `a1z-handover/docs/usbcan-official-startup-validation-20261120.md`。

数据路径：RK 启动代理的用户私有 Unix socket → NX 上 SSH 转发的用户私有 socket → NX 上带现有遥控令牌认证的 `/api/arm-startup` → DPilot。代理只接受固定服务启动，没有通用 shell 或停止接口；不自动重发启动请求。夹爪经 NX `/api/gripper` 转发至 A1Z 现有控制服务，须控制服务就绪、新鲜反馈且遥控连接有效。命令响应丢失时须检查并复核，不能自动重试。

本次设备实际状态：RK 未发现 USB-CAN；`a1z-controller.service` 为 inactive/disabled；启动代理及 NX 转发在线；接口拒绝未授权请求。适配器插入、实际启动、夹爪初始化和开合均尚未在连接硬件时验证。掌机没有更新，安装包只在本机构建。

RK 服务和代理源来自本仓库 `config/systemd/dpilot-a1z-start-broker.service`、`scripts/dpilot_a1z_start_broker.py`；NX 服务源为 `config/systemd/a1z-rk-forward.service`、`config/systemd/dpilot-handover-readonly.service` 与 `scripts/dpilot_handover_readonly_proxy.py`。NX 改动前备份在 `/home/jszr/.local/lib/dpilot/backup-arm-start-20200221-180754/`（RK/NX 系统时间可能不准）。

## 启动失败后的手动重试（2026-11-21）

USB-CAN 枚举不代表机械臂供电，供电还受现场急停等设备控制。RK 启动代理在状态查询首次观察到 `failed` 后保留至少 5 秒供掌机显示失败，然后仅对 `a1z-controller.service` 执行 `reset-failed` 并重新读取状态；没有自动启动或重发动作。清除失败或状态读取异常时保持不可启动，之后限频重试清除。恢复为 `inactive` 且有唯一适配器后，仍须操作员手动点击启动。systemd 日志保留失败原因；清除标记不证明供电、夹爪或机械臂已就绪。若掌机未查询状态，计时从下次查询开始。

机械臂右上角“停止并保持”依赖正在运行的控制器与有效掌机会话；动作执行中仍可请求保持。未建立会话时显示“停止不可用”，命令结果通过页面提示反馈。它是软件位置保持，不是物理急停；未验证当前现场停止距离或断电行为。

本次 RK 代理备份为 `/home/firefly/a1z-handover/dpilot_a1z_start_broker.py.before-failed-reset-20261121`。更新后状态接口实测从 `failed` 恢复为 `inactive`、`can_start=true`，未发送机械臂启动命令。掌机安装包 `build/arm-retry-android/DPilot-arm-retry.apk` 已覆盖安装到 Retroid Pocket 4，保留应用数据；版本号仍为 0.8.3。状态恢复和停止请求已完成模拟软件测试，未对机械臂做实物动作验证。

## 机械臂控制服务重启（2026-11-21）

机械臂断电造成 SDK 硬故障时，控制线程可能退出而 systemd 服务仍为 `active`；这不是 `failed` 状态自动清除能处理的情况。DPilot 0.8.6 在动作面板提供“重启机械臂”，SDK 处于硬故障时也会显示重启入口。首次点击只显示提示，必须再次长按确认 1.2 秒才会提交；取消、短按、离开页面或控制上下文丢失不会执行。确认后，认证代理请求 RK 固定服务先 stop，确认已停止且唯一 USB-CAN 仍存在后才提交 start；停止超时、失败或适配器不在时不继续启动。启动可能使能机械臂并张开夹爪。响应丢失显示未确认，不自动重试；须先检查状态。

RK 与 NX 代理分别备份在 `/home/firefly/a1z-handover/dpilot_a1z_start_broker.py.before-restart-ui-20261121`、`/home/jszr/.local/lib/dpilot/dpilot_handover_readonly_proxy.py.before-restart-ui-20261121`。本次用户确认机械臂断电后，旧故障服务已正常停止，`MainPID=0`；未执行物理重启。重启链路、认证拒绝和长按防误触已模拟测试，在线只验证未授权请求拒绝及服务仍 inactive；故障后的真实重启尚未实测。
