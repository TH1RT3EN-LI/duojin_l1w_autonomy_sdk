# Android HTTP 契约验证记录（2026-08-01）

## 摘要

本文记录 Android APK 第一版依赖的 HTTP API 在后端 dry-run 服务中的验证结果。它证明接口形状、互斥规则和 Windows 到 WSL 访问路径，不证明真实音频对话质量。

## 目的

验证 Android APK 第一版依赖的 WSL/工控机 HTTP API 在当前后端实现中仍可用。该验证不依赖 Android 真机，使用后端 dry-run 服务证明接口形状、互斥规则和 Windows 到 WSL 访问路径。

## 后端启动

```bash
voice_agent_ws/scripts/run_voice_control_service.sh --host 0.0.0.0 --port 18765 --dry-run
```

服务最终输出：

```text
m260c_voice_control_service listening on http://0.0.0.0:18765 dry_run=true
```

验证后已停止服务，未留下 `voice_control_service` 后台进程。

## WSL 本地 HTTP 验证

`GET /health`：

```json
{"dry_run":true,"guide_scene_count":3,"ok":true,"service":"m260c_voice_control_service","state":"idle","status":"ok","version":"0.2.0"}
```

`GET /guide/scenes`：

```json
{"count":3,"ok":true,"scenes":[{"id":"entrance","title":"入口导览","audio_ready":true},{"id":"main_exhibit","title":"核心展区","audio_ready":true},{"id":"closing","title":"结束说明","audio_ready":true}]}
```

`GET /voice/status` 初始状态：

```json
{"ok":true,"state":"idle","busy":false,"dialogue_running":false,"guide_playing":false}
```

## 控制流验证

播放导览：

```bash
curl -X POST http://127.0.0.1:18765/guide/play \
  -H 'Content-Type: application/json' \
  -d '{"scene_id":"entrance"}'
```

结果：

```json
{"ok":true,"state":"guide_playing","mode":"guide_playing","dry_run":true}
```

导览中直接开启对话，验证互斥：

```json
{"ok":false,"error_code":"guide_playing","error":{"code":"guide_playing"}}
```

用户确认后强制开启对话：

```bash
curl -X POST http://127.0.0.1:18765/voice/dialogue/start \
  -H 'Content-Type: application/json' \
  -d '{"audio_source":"alsa","force":true,"max_turns":1,"max_seconds":30}'
```

结果：

```json
{"ok":true,"state":"dialogue_active","mode":"dialogue_active","dry_run":true}
```

对话中播放导览，验证互斥：

```json
{"ok":false,"error_code":"dialogue_running","error":{"code":"dialogue_running"}}
```

停止对话：

```json
{"ok":true,"state":"idle","busy":false,"dialogue_running":false,"guide_playing":false,"stopped":true}
```

## Windows 到 WSL 访问验证

WSL IP：

```text
172.31.164.203
```

Windows PowerShell 访问 WSL dry-run 服务：

```powershell
Invoke-RestMethod -Uri 'http://172.31.164.203:18765/health' -TimeoutSec 5
Invoke-RestMethod -Uri 'http://172.31.164.203:18765/guide/scenes' -TimeoutSec 5
```

两者均返回成功 JSON。PowerShell 的 `ConvertTo-Json` 会把单元素数组显示成标量，例如 `tags:"welcome"`；这是 PowerShell 输出转换行为，Android 原生 HTTP 客户端不会使用该转换。

## 对 Android 的意义

已经证明 Android 第一版依赖的这些端点可用：

- `GET /health`
- `GET /guide/scenes`
- `GET /voice/status`
- `POST /guide/play`
- `POST /voice/dialogue/start`
- `POST /voice/dialogue/stop`

已经证明的业务语义：

- `request_id` 存在，可用于状态栏追踪。
- `audio_ready=true` 的三处导览能由后端返回。
- 导览与对话互斥规则有效。
- `force=true` 抢占路径有效。
- WSL 服务绑定 `0.0.0.0` 后，Windows 侧可用 WSL IP 访问。

尚未证明：

- Android 11 真机通过 Wi-Fi/同网段访问该 WSL IP。
- Android App UI 发出的 HTTP 请求在真机上实际成功。
- 非 dry-run 下真实扬声器播放和 M260C live dialogue。

## 后续脚本化

上述本地 HTTP dry-run 契约已经收进：

```bash
android/scripts/acceptance_non_device.sh --with-http --port 18766
```

本轮该脚本执行通过，并生成：

```text
android/app/build/reports/non_device_acceptance.txt
```
