# Android 真机验收门禁记录（2026-08-01）

## 摘要

本文记录 Android 真机安装前的门禁检查。它的核心作用是避免把非 Android 用户系统或错误 ADB 目标误判为可安装 APK 的遥控设备。

## 目的

避免把非 Android 用户系统的 ADB 目标误认为 Android 11 遥控器/手机。真机安装前必须先证明设备具备 Android APK 安装能力。

## 新增脚本

```text
android/scripts/acceptance_device.sh
```

`android/scripts/install_debug_apk.sh` 现在直接调用该验收脚本，而不是无检查地执行 `adb install`。

Windows 侧脚本也补了同样的设备检查：

```text
android/scripts/install_debug_apk_windows.ps1
```

Windows 侧同样支持 `ANDROID_ACCEPTANCE_HOST` 和 `ANDROID_ACCEPTANCE_EXPECT_SCENE` 环境变量。

## 安装前检查

脚本会在安装前验证：

- `adb` 存在。
- APK 存在。
- 恰好一个 `adb devices` 状态为 `device` 的目标。
- `getprop ro.build.version.sdk` 可用且为数字。
- SDK 版本不低于 app `minSdk=23`。
- `command -v pm` 能找到 Android package manager。

只有这些检查全部通过，才执行：

```bash
adb install -r app-debug.apk
```

安装后继续验证：

- `pm list packages com.m260c.voicecontrol` 能看到包名。
- `am start -n com.m260c.voicecontrol/.MainActivity` 能启动。
- `dumpsys window` 能看到当前焦点属于该 package。
- `uiautomator dump` 能看到核心 UI 入口：
  - IP 输入：`content-desc="工控机 IP"`
  - 连接按钮：`content-desc="连接"`
  - 状态栏：`content-desc="状态栏"`
  - 对话模式开关：`content-desc="对话模式"`
  - 停止导览按钮：`content-desc="停止导览"`
  - 导览景点区域：`content-desc="导览景点"`

脚本支持在验收时注入后端地址，便于验证 Android 真机到 WSL/工控机 HTTP 服务的闭环：

```bash
ANDROID_ACCEPTANCE_HOST=192.168.1.20 \
ANDROID_ACCEPTANCE_EXPECT_SCENE=入口 \
android/scripts/acceptance_device.sh
```

`ANDROID_ACCEPTANCE_HOST` 会通过 Activity intent extra `control_host` 写入 App 的 IP 输入框并触发刷新；`ANDROID_ACCEPTANCE_EXPECT_SCENE` 用于确认某个导览景点文本已经从 `/guide/scenes` 渲染到真机界面。

## 当前设备验证结果

在当前连接状态下运行：

```bash
android/scripts/acceptance_device.sh
```

结果在安装前失败：

```text
[FAIL] Expected exactly one ready Android device, blocked devices: bc0014408212c8d2490:no permissions (missing udev rules? user is in the plugdev group); see [http://developer.android.com/tools/device.html]
```

该失败符合预期：当前 BUSID `3-1` 是 `ADB Interface, Digital_Array_Mic`，先前已确认不是标准 Android 用户设备；本次脚本没有执行安装。

验证后已停止 ADB daemon。

## .gitignore

root `.gitignore` 已补 Android 本地生成物：

- `/android/.sdk/`
- `/android/.sdk-win/`
- `/android/.gradle/`
- `/android/.debug.keystore`
- `/android/local.properties`
- `/android/captures/`
- `/android/build/`
- `/android/app/build/`
- `/android/*.apk`
- `/android/*.apks`
- `/android/**/*.iml`

`android/.gitignore` 也保留同类规则。SDK、构建产物、debug keystore 和报告不会进入版本控制。

## 结论

真机安装路径现在有了明确门禁。连接真正 Android 11 遥控器/手机后，运行：

```bash
android/scripts/acceptance_device.sh
```

通过后才能认为“APK 已在 Android 11 设备上安装、启动并显示核心入口”这一项完成。若同时提供 `ANDROID_ACCEPTANCE_HOST` 和 `ANDROID_ACCEPTANCE_EXPECT_SCENE` 并通过，则可以证明真机已连通 WSL/工控机 HTTP 后端并渲染导览景点。
