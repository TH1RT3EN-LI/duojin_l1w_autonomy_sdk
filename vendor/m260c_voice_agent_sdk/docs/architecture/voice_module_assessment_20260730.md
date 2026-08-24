# 语音模块当前评估与 Android 遥控器入口规划（2026-07-30）

## 摘要

当前项目目标是把 M260C 语音模块工程化为机器狗导览语音后端：机器人伴随人类导览，在指定景点由遥控端触发播放固定介绍语音，并由遥控端开启/关闭基于景点与公园知识库 RAG 的实时对话模式。Android、CLI 模拟器和 7447 Web 页面都只是控制/状态入口，不采集、不上传、不播放音频；M260C 麦克风、扬声器、Qwen Realtime、VAD、RAG、动作安全和日志仍统一在 WSL/最终工控机侧。

截至 2026-08-03，脚本模拟 Android 入口的做法对 HTTP 契约、状态机、互斥冲突和按钮级功能已经足够，但它不能证明浏览器/触屏布局、Windows 到 WSL 的端口穿透、真实 Android WebView/浏览器行为。为补齐该缺口，新增第三种入口：同网段公开 HTTP 网页 `m260c_voice_control_web`，默认监听 `0.0.0.0:7447`，页面布局与 Android 入口一致，功能走同一套 `/health`、`/guide/*`、`/voice/*` API。

WSL 代表机器人工控机、Windows 或同网段另一台机器代表遥控机的测试方法可靠，但可靠范围是控制面、网络面和软件环境一致性验证；它不能替代最终机器狗上的声学回声、供电稳定性、移动噪声、USB 稳定性和真实机器狗动作 API 验收。当前 Windows 宿主机上的 M260C 麦克风和 USB 声卡已能通过 `usbipd` attach 到 WSL 并在 `lsusb` 中出现；ALSA 枚举在本次会话中出现过短暂不稳定，需要后续硬件验收继续记录。

## 总体判断

截至当前工作区最新证据，语音模块已经从“demo”发展成了一个有工程骨架、验收脚本、日志体系和安全边界的语音助手框架；但还不能说“已经被证明能够完整流畅地 live 对话”。

更准确地说：

- 离线框架：基本成立，最新离线验收为 `ok`。
- Qwen Realtime 单轮 WAV/图片输入：已在线证明可用。
- live 麦克风多轮对话：历史上跑通过，但当前硬件环境下还没有最新 `ok` live acceptance 报告。
- 硬件链路：麦克风/扬声器链路可见、可录、可放，但真实人声质量仍缺当前受控证据。
- 真机动作：本地 FSM、handoff、bridge 骨架已完成；真实机器狗 SDK/API 执行回执缺失。
- 总审计：最新 `voice_agent_ws/reports/goal_audit/20260801_052112/report.md` 为 `complete=false`，`ok=9 warn=2 fail=1 missing=1`。Android HTTP 契约、CLI 模拟器和全场景导览播放已经为 `ok`，HTTP 启动的当前 live dialogue 仍缺失。

所以，语音模块“设计上已经支持完整对话路径”，但“证据上尚未证明当前设备环境中能稳定流畅地完整对话”。

## 目前成果

已完成的核心能力：

- 本地音频管线：ALSA/TCP/WAV 输入，本地 VAD，低能量 turn 过滤。
- Qwen Omni Realtime 客户端：音频输入、语音输出、事件 drain、重连、图片输入。
- 语音与结构化输出分离：不再要求模型朗读 Markdown/JSON；本地生成结构化动作日志。
- 动作安全层：白名单、参数限制、`stop` 直执行、移动/姿态二次确认、取消/超时。
- JSONL handoff 与 command bridge：为真实机器狗 API 接入保留了安全边界。
- 会话日志：`session.jsonl`、WAV、音频指标、Qwen events、动作结果、错误留痕。
- 验收体系：offline、hardware、online Qwen、vision、image、handoff、robot bridge、goal audit。
- live 验收入口：`generate_live_qwen_acceptance_report.sh --max-turns 2 --max-seconds 60 --min-turns 2` 已有，但还需要真实运行得到 `ok`。

当前强证据：

- 离线验收：`voice_agent_ws/reports/offline_acceptance/20260715_210357/report.md`
- 在线 Qwen WAV：`voice_agent_ws/reports/online_acceptance/20260715_203707/report.md`
- 在线 Qwen 图片输入：`voice_agent_ws/reports/online_acceptance/20260715_203637/report.md`
- 真实 bridge 当前失败但原因明确：`voice_agent_ws/reports/robot_bridge_acceptance/20260715_205742/report.md`

## 多视角评估

### 产品视角

现在已经适合进入“遥控器入口 + 场景导览播放 + 对话模式开关”的阶段。新任务不要求一上来解决全部自然对话能力，而是需要一个清晰入口控制语音模块状态。这正好可以把复杂语音模块包装成几个稳定按钮。

### 工程架构视角

当前方向是对的。语音助手本体保持 Python/WSL/机器人侧服务，Android 只做入口和状态控制。不要把 Qwen、VAD、硬件音频、机器狗动作安全逻辑塞进 Android App。Android 应该是薄客户端。

更明确地说，Android 不应采集麦克风、不应上传音频、不应播放助手语音、不应读取或管理 WAV 文件。它只发“播放某景点导览 / 开启对话 / 关闭对话 / 查询状态 / 查看错误”的 HTTP 请求。M260C 麦克风采集、外接扬声器播放、Qwen Realtime 会话、VAD、动作安全与日志都在 WSL 或最终工控机侧完成。

### 稳定性视角

还缺 live 长时间证据。短期应避免承诺“流畅对话已完成”。需要至少一次当前硬件下的 bounded live 验收为 `ok`，再做 5-10 分钟 soak test，观察回声、自激、空转写、播放后缓存清理。

### 安全性视角

动作安全边界做得比较扎实。Android 遥控器也必须复用这个边界：按钮不能直接调用真机动作 API，必须走后端的 action FSM、guide controller、dialogue controller。

### 测试与调试视角

目前优势明显：已有报告、日志、单测、总审计。Android 任务应该延续这个风格：每次按钮操作要进入日志，App 能看到当前模式、错误、最后一条播放/对话状态。

### Windows 开发视角

可行。Android App 可在 Windows 上用 Android Studio 开发；语音后端可继续在 WSL 或同局域网 Linux 主机运行。关键不是 IDE，而是定义一个稳定的 HTTP/WebSocket 控制 API，避免 Android 直接依赖 WSL 路径或 shell 脚本。

## 对 Android 遥控器任务的建议架构

建议新增一个“语音控制网关”：

```text
Android 遥控器 App
   -> HTTP/WebSocket API
      -> voice agent control service
            -> guide playback controller
            -> dialogue mode controller
            -> existing Qwen/live runner
            -> existing action FSM / handoff / logs
                     -> M260C 麦克风 + 配置的 USB/外接扬声器
```

Android 第一版只做四类能力：

1. 景点导览列表
   显示景点名称、简介、播放按钮。

2. 播放导览语音
   点击后让后端播放对应介绍音频。第一版优先使用预生成 WAV/MP3 或本地 TTS 产物，不要把导览播放和实时对话混在一起。

3. 开启/关闭对话模式
   开启：后端启动 bounded/live dialogue service。
   关闭：后端停止监听、关闭 Qwen session、释放音频设备。

4. 状态显示
   `空闲 / 播放导览中 / 对话中 / 错误 / 麦克风不可用 / Qwen 未连接 / 扬声器不可用`。

建议后端 API 最小集合：

```text
GET  /health
GET  /voice/status
POST /voice/dialogue/start
POST /voice/dialogue/stop
GET  /guide/scenes
POST /guide/play
POST /guide/stop
GET  /logs/latest
```

## 下一步开发顺序

1. 先做后端控制服务，不急着写 Android UI。
   把现在的脚本式 runner 包成常驻服务：能启动/停止 live 对话，能播放指定导览音频，能返回状态。

2. 建立导览内容注册表。
   例如 `site_content/guide_scenes.json`：景点 ID、标题、文本、音频文件、时长。

3. 实现播放队列和互斥状态。
   导览播放和对话模式不能同时抢扬声器/麦克风。规则应明确：播放导览时暂停对话；开启对话时停止导览或提示确认。

4. 做 Android 原型。
   内有大按钮的 grid，每个按钮代表一处需要播放的景点 + 对话模式开关 + 底部状态条即可。不要做复杂聊天 UI，先把入口做好。

5. 跑真实验收。
   Android 点导览，机器狗/外接扬声器播放正确音频；Android 开启对话，后端生成 live acceptance 报告；Android 关闭对话，音频设备释放，日志完整；网络断开、Qwen 失败、设备忙时 App 能显示明确状态。

## 2026-07-30 第一阶段推进

本轮开始把上述规划落到 WSL/工控机侧控制服务：

- 新增 `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_service.py`：基于 Python 标准库 `ThreadingHTTPServer` 的 HTTP 控制服务，不引入额外 Web 框架依赖。
- 新增 `voice_agent_ws/scripts/run_voice_control_service.sh`：WSL/工控机侧启动入口，默认可绑定 `0.0.0.0:8765` 供同网段 Android 访问。
- 导览景点注册表现在集中在 `voice_agent_ws/site_content/guide_scenes.json`，字段包括 `id/title/description/text/audio_file/duration_s/tags`。第一阶段音频播放使用 WAV 文件；缺音频时 `/guide/scenes` 会返回 `audio_ready=false`，非 dry-run 播放会拒绝。
- 新增 `m260c_voice_control_service` console entry point，便于 ROS2/Python 安装后统一调用。

当前 HTTP API：

```text
GET  /health
GET  /voice/status
POST /voice/dialogue/start
POST /voice/dialogue/stop
GET  /guide/scenes
POST /guide/play
POST /guide/stop
GET  /logs/latest
```

状态与互斥规则：

- 状态第一版包括 `idle`、`guide_playing`、`dialogue_active`、`error`。
- `guide_playing` 时启动对话默认返回 `409 guide_playing`；请求体带 `force=true` 时先停止导览再启动对话。
- `dialogue_active` 时播放导览默认返回 `409 dialogue_running`；请求体带 `force=true` 时先停止对话再播放导览。
- `guide/stop` 和 `dialogue/stop` 幂等；未运行时也返回成功和当前 `idle` 状态。
- 每个 HTTP 响应都会带 `request_id`；错误响应有顶层 `error_code`，Android 不需要解析自然语言错误。
- 控制事件写入 `voice_agent_ws/logs/control_service/events.jsonl`，`GET /logs/latest` 返回最近控制事件和最新 voice session 路径。

Android 第一版对接建议：

- 使用 `GET /health` 做连接检测，显示 WSL/工控机 IP、端口和服务可用性。
- 使用 `GET /guide/scenes` 渲染景点按钮；`audio_ready=false` 的按钮置灰或显示“音频未准备”。
- 点击景点按钮调用 `POST /guide/play {"scene_id":"..."}`；遇到 `409 dialogue_running` 时提示用户先关闭对话，或提供“强制播放”二次确认后带 `force=true`。
- 对话模式开关调用 `POST /voice/dialogue/start` 和 `POST /voice/dialogue/stop`；遇到 `409 guide_playing` 时提示用户先停止导览，或二次确认后带 `force=true`。
- UI 状态轮询 `GET /voice/status`；第一版不需要 WebSocket/SSE。

本阶段测试边界：

- 已补 `test_voice_control_service.py`，覆盖导览列表、音频准备状态、dry-run 导览播放、对话启动、互斥冲突、force 抢占、幂等 stop 和响应 `request_id`。
- 还没有在真实端口上启动服务做同网段 Android 访问测试；sandbox 内部不允许单测监听 socket，因此该项应在实际 WSL/Windows 网络环境中验收。
- 旧状态：当时还没有真实播放导览音频；2026-08-01 已通过 HTTP 非 dry-run 补齐 `entrance/main_exhibit/closing` 三段导览播放证据。
- 还没有通过 Android/CLI 的 HTTP 控制面触发 live dialogue 并生成当前 `ok` 的 live/dialogue HTTP acceptance 报告；这需要人与 M260C 麦克风同步配合进行。

建议下一步拆成三个短迭代：

1. **控制服务验收**：在 WSL 中运行 `scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run`，从 Windows 和 Android 同网段访问 `/health`、`/guide/scenes`、`/voice/status`，确认防火墙和 WSL IP 路径。
2. **导览播放验收**：准备 2-3 个真实 WAV 导览音频，放入 `voice_agent_ws/site_content/guide_audio/`，去掉 `--dry-run` 后验证 `/guide/play` 能通过配置的 USB/ALSA 扬声器播放，`/guide/stop` 能停止。
3. **对话模式验收**：接入 M260C 后用 Android 或 curl 调用 `/voice/dialogue/start`，先带 `max_turns=2/max_seconds=60` 做 bounded live 测试，跑出 `reports/live_acceptance/` 或 session analysis 证据，再做 5-10 分钟稳定性测试。

## 结论

现在的语音模块不是“完成品”，但已经是一个适合继续产品化的工程底座。它最适合承担 Android 遥控器背后的语音后端：负责导览播放、对话模式、Qwen Realtime、音频设备和日志验收。

下一阶段的关键不是继续堆语音算法，而是把它服务化：稳定的控制 API、明确的状态机、导览播放资源管理、Android 简洁入口，以及一次当前硬件上的 live 对话验收。

## 2026-08-01 第二阶段推进

本轮围绕 Android 入口的 HTTP 控制面继续推进，重点是把第一阶段雏形变成 Android 11 可直接对接、CLI 可模拟、测试可复跑的接口。

已完成：

- HTTP 服务升级到 `0.2.0`，补齐 `OPTIONS` 预检、CORS 头、无缓存头、JSON body 校验、`X-Request-ID` 透传、`response_timestamp` 和稳定 `error_code`。
- 状态接口增强：`GET /voice/status` 现在返回 `allowed_actions`、`active_job`、`active_scene_id`、`dialogue_running`、`guide_playing`、`last_session_path` 和控制服务进程日志路径。
- 新增控制端点：`POST /voice/dialogue/toggle` 和 `POST /voice/stop`，更贴近 Android 的对话模式开关和全局停止按钮。
- 后台对话/播放进程输出改写入 `logs/control_service/*.stdout.log` 与 `*.stderr.log`，避免长时间 live 对话 stdout/stderr PIPE 堵塞。
- live 对话播放路径继续强化：`assistant_spoken_text` 用于播放，`assistant_structured_text` 用于日志和动作解析；若 spoken transcript 中出现 Markdown/JSON/XML/action 标记，或存在结构化标记但没有干净 spoken transcript，则该段 assistant audio 会被 suppress，避免把 Markdown/结构化内容念出来。
- 新增命令行 Android 模拟器 `voice_control_client.py` 与 `scripts/run_voice_control_client.sh`。交互模式提供景点键、对话模式开关、停止导览、全部停止、日志和状态栏；非交互模式可直接发 `status/scenes/play/toggle-dialogue/stop-all` 等命令。
- 新增控制服务验收 `control_service_acceptance.py` 与 `scripts/generate_control_service_acceptance_report.sh`。默认可做后端 dry-run 合约验收；`--embedded-http` 会启动临时 dry-run HTTP 服务并通过真实 HTTP 客户端验证端点。
- 新增机器可读接口契约验收 `control_api_contract_acceptance.py`，对 `docs/test/voice_control_http_api_contract_20260801.json`、响应 envelope、GET/POST 端点形状和稳定错误码做离线校验。
- 新增 CLI 模拟器验收 `control_client_acceptance.py`，通过临时 dry-run HTTP 服务验证命令行端对 health/scenes/status、景点按钮、对话开关、状态栏和 stop-all 的真实 HTTP 调用。
- 新增 Windows SAPI 导览音频生成脚本 `scripts/generate_guide_audio_sapi.ps1`，并生成三段测试导览 WAV：`entrance.wav`、`main_exhibit.wav`、`closing.wav`。最新验收中 `audio_ready_count=3`。
- 新增 `docs/test/voice_control_http_api_20260801.md` 和 `docs/test/voice_control_full_flow_plan_20260801.md`，作为 Android 接口契约、CLI 使用方法和完整流程测试计划的留痕。
- 总审计新增 `android_api_contract_spec`、`android_control_service_contract`、`android_cli_simulator_contract`、`guide_playback_through_http` 和 `dialogue_mode_through_http` gates，接口、CLI 和真实功能路径会进入后续 `goal_audit`。

最新控制面证据：

- `voice_agent_ws/reports/control_api_contract_acceptance/20260801_051711_077832/report.md`
- `voice_agent_ws/reports/control_service_acceptance/20260801_051725/report.md`
- `voice_agent_ws/reports/control_client_acceptance/20260801_051731_473647/report.md`
- `voice_agent_ws/reports/guide_playback_acceptance/20260801_052051_705913/report.md`
- `voice_agent_ws/reports/goal_audit/20260801_052112/report.md`
- 状态：`ok`
- 模式：`embedded_http_dry_run`
- 覆盖：接口契约、`GET /health`、`GET /guide/scenes`、`GET /voice/status`、`POST /guide/play`、互斥冲突、`POST /voice/dialogue/toggle`、`POST /voice/stop`、CLI 景点按钮、对话开关、状态栏和 stop-all
- 导览音频：`scene_count=3`，`audio_ready_count=3`
- 非 dry-run 导览播放：`entrance`、`main_exhibit`、`closing` 均通过 HTTP 控制面触发，`returncode=0`，播放后回到 `idle`
- 单元测试：`112` tests passed

仍不能据此宣称完成的部分：

- `embedded_http_dry_run` 证明的是接口、状态机、互斥和 Android 请求形状，不证明真实扬声器已经播放。
- 三段测试导览 WAV 是 Windows SAPI 生成的测试语音，不是最终正式导览录音。
- 当前还需要用同一 HTTP 接口完成 M260C 麦克风 live 对话、停止释放和短时 soak。

## 2026-08-03 第三入口：同网段 Web 遥控页

本轮新增浏览器入口，用于在 WSL 部署服务后从 Windows 或同网段机器直接访问，补齐 CLI 模拟器无法覆盖的触屏/浏览器/端口穿透验证。

新增文件：

- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/voice_control_web.py`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/index.html`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.css`
- `voice_agent_ws/src/m260c_voice_agent/m260c_voice_agent/web_remote/app.js`
- `voice_agent_ws/scripts/run_voice_control_web.sh`
- `voice_agent_ws/src/m260c_voice_agent/tests/test_voice_control_web.py`

启动方式：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447 --dry-run
```

访问方式：

```text
http://<WSL_OR_ROBOT_IP>:7447/
```

该 Web 服务在同一端口同时提供静态页面和控制 API：

```text
GET  /
GET  /app.css
GET  /app.js
GET  /health
GET  /voice/status
GET  /guide/scenes
POST /guide/play
POST /guide/stop
POST /voice/dialogue/start
POST /voice/dialogue/stop
POST /voice/dialogue/toggle
POST /voice/stop
GET  /logs/latest
```

界面与 Android 第一版保持同构：

- 顶部：工控机 IP 输入框、连接、刷新。
- 中部：状态栏，显示 `state`、dry-run/real、base URL、`request_id` 和错误。
- 控制行：对话模式开关、停止导览。
- 下方：由 `/guide/scenes` 动态渲染景点大按钮；`audio_ready=false` 且非 dry-run 时禁用。
- 互斥：导览中开启对话、对话中播放导览都会先显示确认，再带 `force=true` 重试。

工程判断：

- CLI 模拟器当前没有核心契约缺失；它仍是自动化验收和终端调试的首选入口。
- Web 入口不是替代 CLI，而是补齐“浏览器实际点击 + Windows 端口穿透 + 同网段遥控机访问”的人工验收面。
- 如果 Web 入口在 Windows/同网段浏览器中稳定通过 dry-run 和非 dry-run 导览播放，则 APK 的 HTTP/API 侧大概率也成立；APK 仍需独立安装、启动和 Android 真机渲染验收。
- 旧的真机动作 bridge 缺口仍然存在；Android 控制服务不等于真实机器狗动作 API 已完成。
