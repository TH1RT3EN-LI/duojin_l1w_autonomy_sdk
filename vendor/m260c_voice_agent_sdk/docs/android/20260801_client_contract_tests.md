# Android 客户端契约测试记录（2026-08-01）

## 摘要

本文记录 Android 客户端中可脱离真机验证的 URL 规范化契约。它用于提前发现输入解析问题，避免把基础客户端错误留到真机安装阶段才暴露。

## 目的

在没有 Android 11 真机 UI 运行环境的前提下，先把 Android 客户端中可脱离 Android runtime 验证的逻辑脚本化，降低真机阶段才暴露基础输入解析问题的风险。

## 本轮改动

新增：

- `android/app/src/main/java/com/m260c/voicecontrol/RemoteEndpoint.java`
- `android/tests/java/com/m260c/voicecontrol/RemoteEndpointTest.java`
- `android/scripts/test_jvm_contracts.sh`

`MainActivity` 继续负责 UI 和 HTTP 调用，但 IP/base URL 规范化改为调用 `RemoteEndpoint.normalizeBaseUrl(...)`。

## 覆盖内容

`RemoteEndpointTest` 覆盖：

- 空输入、空白输入返回无效。
- 裸 IPv4 自动补 `http://` 和默认端口 `8765`。
- 带端口输入保留端口。
- 输入前后空白会 trim。
- 完整 `http://.../` 会去掉尾部 `/`。
- `https://host:port` 保留。
- 非 HTTP scheme，例如 `ftp://...`，直接判为无效。
- IPv6 bracket 输入，例如 `[::1]`，规范为 `http://[::1]:8765`。

## 发现并修复的问题

初次测试发现：

```text
expected=null actual=http://ftp:8765
```

原因是旧逻辑只识别 `http://` 和 `https://`，遇到 `ftp://...` 会错误地把它当作裸 host，再拼成 `http://ftp://...`。已修复为：

- 任何带 scheme 的输入先识别 scheme。
- 只允许 `http` 和 `https`。
- 其他 scheme 直接返回无效。

## 验证命令

```bash
android/scripts/test_jvm_contracts.sh
android/scripts/build_debug_apk.sh
android/scripts/verify_debug_apk.sh
git diff --check
```

结果：

```text
RemoteEndpointTest OK
Built /home/wuzg/ros/android/app/build/outputs/apk/debug/app-debug.apk
Verified /home/wuzg/ros/android/app/build/outputs/apk/debug/app-debug.apk
```

当前 APK 大小：

```text
29K android/app/build/outputs/apk/debug/app-debug.apk
```

## 结论

已证明 Android 客户端的 IP/base URL 规范化规则可在 JVM 层稳定复现，且修复后 APK 仍可构建和通过元数据/签名自检。真机阶段仍需要验证实际 UI、SharedPreferences 持久化和 Android 网络请求行为。
