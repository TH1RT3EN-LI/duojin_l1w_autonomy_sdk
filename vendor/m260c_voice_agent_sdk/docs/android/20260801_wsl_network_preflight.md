# WSL 模拟工控机网络预检（2026-08-01）

## 摘要

本文说明 WSL 作为机器人工控机替身时，Android、浏览器或同网段设备应如何访问控制服务。它用于排除网络暴露问题，避免把连不通误判为 APK 或 Web 遥控逻辑错误。

## 目标

Android 遥控器只会向指定 IP 发 HTTP 请求。当前 WSL 模拟机器人工控机时，要先证明 Android 所在网络能访问控制服务端口。原生 Android APK 和 CLI 默认使用 `8765`；2026-08-03 新增的浏览器遥控页默认使用 `7447`，且网页与 API 共用该端口。

```text
http://<目标IP>:8765
http://<目标IP>:7447
```

否则 App 状态栏会显示连接失败，但根因可能是 WSL/Windows 网络暴露问题，不是 APK 逻辑问题。

## WSL 内启动服务

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_service.sh --host 0.0.0.0 --port 8765 --dry-run
```

若测试公开 Web 遥控入口：

```bash
cd /home/wuzg/ros/voice_agent_ws
scripts/run_voice_control_web.sh --host 0.0.0.0 --port 7447 --dry-run
```

在 WSL 内先确认服务正常：

```bash
curl http://127.0.0.1:8765/health
curl http://127.0.0.1:8765/guide/scenes
```

## Android 应输入哪个 IP

最终工控机部署时，输入工控机在局域网里的 IP。

当前 WSL 模拟时有两种可能：

- 若 WSL 网络对局域网可见，输入 WSL 的 IP。
- 若 WSL2 使用默认 NAT，Android 通常不能直接访问 WSL IP，需要输入 Windows 主机 IP，并在 Windows 上把 `8765` 转发到 WSL。

WSL 内查看候选 IP：

```bash
hostname -I
```

Windows 侧查看局域网 IP：

```powershell
Get-NetIPAddress -AddressFamily IPv4 |
  Where-Object {$_.IPAddress -notlike '127.*'} |
  Select-Object InterfaceAlias,IPAddress
```

## Windows 端口转发提示

如果 Android 不能访问 WSL 服务，可以在 Windows 管理员 PowerShell 中配置端口转发。示例中的 `<WSL_IP>` 来自 `hostname -I`，`<WINDOWS_LAN_IP>` 是 Android 同网段能访问的 Windows IP：

```powershell
netsh interface portproxy add v4tov4 listenaddress=<WINDOWS_LAN_IP> listenport=8765 connectaddress=<WSL_IP> connectport=8765
```

Web 入口对应：

```powershell
netsh interface portproxy add v4tov4 listenaddress=<WINDOWS_LAN_IP> listenport=7447 connectaddress=<WSL_IP> connectport=7447
```

同时需要允许 Windows 防火墙入站 TCP `8765` 或 `7447`。这是 Windows 主机网络配置，不属于 APK 内部逻辑。

移除转发：

```powershell
netsh interface portproxy delete v4tov4 listenaddress=<WINDOWS_LAN_IP> listenport=8765
```

Web 入口移除：

```powershell
netsh interface portproxy delete v4tov4 listenaddress=<WINDOWS_LAN_IP> listenport=7447
```

## 判定标准

在把 APK 问题纳入排查前，先用 Android 同网段的另一台设备或 Android 浏览器访问：

```text
http://<目标IP>:8765/health
http://<目标IP>:7447/health
```

能看到 JSON 响应后，再打开 App 输入同一个 IP。App 会自动拼成 `http://<目标IP>:8765`；Web 遥控页则直接打开 `http://<目标IP>:7447/`。
