# 遥控端文档

## 摘要

本目录保存遥控端相关文档。Android APK、CLI 模拟器和 7447 Web 页面都只是控制和状态入口；它们不采集、不上传、不播放音频。

## 当前推荐入口

同网段浏览器调试优先阅读 [20260803_web_remote_entry.md](20260803_web_remote_entry.md)。7447 Web 页面最适合快速验证 WSL 或工控机上的控制服务是否可达。

继续 Android APK 时，从 [20260801_android_remote_entry.md](20260801_android_remote_entry.md) 开始。APK 交付和手动验收使用 [20260801_apk_handoff.md](20260801_apk_handoff.md)，网络连通性先查 [20260801_wsl_network_preflight.md](20260801_wsl_network_preflight.md)。

## 过程记录

构建验证、非真机验收、真机门禁、客户端契约测试和 HTTP 契约验证仍保留在本目录。它们解释遥控端为什么保持为纯 HTTP 客户端，也方便后续定位 Android 或网络问题。
