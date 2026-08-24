# L1W 遥控器：Apple 风格浅色 / 深色配色设计规范

版本：v1.0  
适用范围：`duojin_l1w_android_remote` QML 界面  
设计目标：采用 Apple Human Interface Guidelines 的语义化系统色彩体系，让 L1W 遥控器支持浅色、深色两套外观，并在不改变信息层级的前提下自动切换。

当前落地状态：第一阶段已完成。当前 APK 使用 Apple 风格浅色方案，暂不提供主题切换；深色令牌保留在本规范中，待下一阶段接入。

## 1. 设计原则

本方案对齐 Apple 的系统色彩思路：颜色表达语义，不直接表达组件类型。背景、表面、正文、次要文字、分隔线、链接和状态色分别承担稳定职责。

- 浅色模式以白色主背景、浅灰层级和黑色文字为基础。
- 深色模式以近黑色主背景、深灰层级和白色文字为基础。
- 不使用纯黑大面积填充；深色模式使用分层的近黑色，避免界面糊成一块。
- 同一个颜色只表达一个语义。例如红色只用于危险/急停，不同时用于普通装饰。
- 状态信息除颜色外必须有文字、图标或形状辅助，避免只依赖颜色区分。
- 颜色令牌统一由 `RemoteTheme` 提供，页面组件不得自行散落硬编码颜色。

## 2. Apple 系统色参考

以下 RGB 值采用 Apple HIG 公布的默认系统色参考值。Apple 提醒这些值可能随系统版本和环境变化；本项目因运行在 Qt/QML Android 设备上，使用等价的静态设计令牌实现，并保留浅色/深色两套值。

| 语义 | 浅色 RGB / Hex | 深色 RGB / Hex | L1W 用途 |
|---|---:|---:|---|
| System Red | 255, 56, 60 / `#FF383C` | 255, 66, 69 / `#FF4245` | 急停、危险操作、错误 |
| System Orange | 255, 141, 40 / `#FF8D28` | 255, 146, 48 / `#FF9230` | 警告、未就绪 |
| System Yellow | 255, 204, 0 / `#FFCC00` | 255, 214, 0 / `#FFD600` | 注意、人工接管 |
| System Green | 52, 199, 89 / `#34C759` | 48, 209, 88 / `#30D158` | 在线、健康、成功 |
| System Mint | 0, 199, 190 / `#00C7BE` | 99, 230, 226 / `#63E6E2` | 辅助状态、传感器 |
| System Teal | 48, 176, 199 / `#30B0C7` | 64, 200, 224 / `#40C8E0` | 导航/深度/辅助信息 |
| System Cyan | 50, 173, 230 / `#32ADE6` | 100, 210, 255 / `#64D2FF` | 视频、网络、数据流 |
| System Blue | 0, 122, 255 / `#007AFF` | 10, 132, 255 / `#0A84FF` | 主操作、选中、链接 |
| System Indigo | 88, 86, 214 / `#5856D6` | 94, 92, 230 / `#5E5CE6` | 高级导航、扩展功能 |
| System Purple | 175, 82, 222 / `#AF52DE` | 191, 90, 242 / `#BF5AF2` | 动作/能力扩展 |
| System Pink | 255, 45, 85 / `#FF2D55` | 255, 55, 95 / `#FF375F` | 仅在需要时使用 |

## 3. 背景和文字层级

### 3.1 浅色模式

| 令牌 | Hex | 说明 |
|---|---:|---|
| `background` | `#F2F2F7` | 页面底色，对应 grouped background |
| `backgroundElevated` | `#FFFFFF` | 卡片、顶部栏、底部导航 |
| `surface` | `#FFFFFF` | 一级容器 |
| `surfaceRaised` | `#F2F2F7` | 按钮、输入框、次级容器 |
| `separator` | `#C6C6C8` | 分隔线、边框 |
| `textPrimary` | `#000000` | 主要正文和标题 |
| `textSecondary` | `#3C3C43` | 约 60% 黑，次要信息 |
| `textTertiary` | `#8E8E93` | 约 30% 黑，辅助说明 |
| `textQuaternary` | `#AEAEB2` | 禁用、弱提示 |

### 3.2 深色模式

| 令牌 | Hex | 说明 |
|---|---:|---|
| `background` | `#1C1C1E` | 页面底色 |
| `backgroundElevated` | `#2C2C2E` | 前景卡片、顶部栏、底部导航 |
| `surface` | `#2C2C2E` | 一级容器 |
| `surfaceRaised` | `#3A3A3C` | 按钮、输入框、次级容器 |
| `separator` | `#545458` | 分隔线、边框 |
| `textPrimary` | `#FFFFFF` | 主要正文和标题 |
| `textSecondary` | `#EBEBF5` | 约 60% 白，次要信息 |
| `textTertiary` | `#EBEBF599` | 约 60% 白的透明度表达 |
| `textQuaternary` | `#EBEBF54D` | 禁用、弱提示 |

## 4. L1W 语义令牌映射

| 当前令牌 | 新语义 | 浅色 | 深色 |
|---|---|---:|---:|
| `background` | 页面背景 | `#F2F2F7` | `#1C1C1E` |
| `surface` | 卡片/导航背景 | `#FFFFFF` | `#2C2C2E` |
| `surfaceRaised` | 按钮/输入框背景 | `#F2F2F7` | `#3A3A3C` |
| `outline` | 边框/分隔线 | `#C6C6C8` | `#545458` |
| `primary` | 主操作/选中 | `#007AFF` | `#0A84FF` |
| `primaryPressed` | 主操作按下 | `#0056B3` | `#0066CC` |
| `textPrimary` | 主文字 | `#000000` | `#FFFFFF` |
| `textMuted` | 次要文字 | `#3C3C43` | `#EBEBF5` |
| `success` | 健康/成功 | `#34C759` | `#30D158` |
| `warning` | 警告/接管 | `#FFCC00` | `#FFD600` |
| `danger` | 急停/危险 | `#FF383C` | `#FF4245` |
| `dangerPressed` | 危险操作按下 | `#C91C26` | `#FF696C` |

## 5. 页面应用规则

### 顶部状态栏

- 背景使用 `surface`。
- 连接正常使用 `success`，未连接使用 `textTertiary`，连接异常使用 `warning`。
- 急停状态使用 `danger` 或 `warning`，同时显示“急停”文字。

### 遥控页面

- 主操作按钮使用 `primary`；按住时使用 `primaryPressed`。
- 急停按钮固定使用 `danger`，不得因为浅色/深色模式改成其他语义色。
- 视频面板使用 `surface`，视频流指示灯使用 `success`。
- 深度流、辅助数据可以使用 `systemTeal` 或 `systemCyan`，但不替代主操作蓝色。

### 地图和导航页面

- 地图容器使用 `surface`，页面底色使用 `background`。
- 当前选中目标使用 `primary`。
- 到达、可通行、导航成功使用 `success`。
- 不可用、风险或人工介入使用 `warning` / `danger`。

### 设置页面

- 输入框使用 `surfaceRaised`，边框使用 `outline`。
- 获得焦点时边框切换为 `primary`。
- 说明文字使用 `textSecondary`，禁用文字使用 `textQuaternary`。

## 6. 实施要求

1. 将 `RemoteTheme.qml` 改为可切换主题令牌，至少提供 `light`、`dark` 两组对象。
2. `Main.qml` 增加 `themeMode`：`system`、`light`、`dark`；默认值为 `system`。
3. Android 系统主题变化时刷新 `RemoteTheme`，若设备无法可靠读取系统主题，则默认使用 `dark`，并允许用户在设置页手动切换。
4. 所有页面只引用 `RemoteTheme`，不得继续使用 `#071019`、`#0E1B27` 等旧暗色值。
5. 文字、图标和状态色的对比度需要在浅色和深色模式分别检查；急停、警告和成功状态不能只靠颜色识别。
6. 颜色方案完成后，至少验证：遥控页、地图页、导航页、设置页、视频流断开、急停、按钮按下和禁用状态。

## 7. 验收标准

- 默认启动时不再固定为旧版深蓝暗色，而是采用 Apple 风格的系统主题策略。
- 浅色模式页面主背景为 `#F2F2F7`，卡片为白色，主操作为 Apple Blue。
- 深色模式页面主背景为 `#1C1C1E`，卡片为 `#2C2C2E`，主操作为 Dark Apple Blue。
- 所有状态色在两种模式下均有独立值。
- 页面组件没有新增散落的颜色字面量。
- 系统切换或设置页切换后，所有页面颜色同步更新。

## 8. 参考资料

- [Apple Human Interface Guidelines — Color](https://developer.apple.com/design/human-interface-guidelines/color)
- [Apple Human Interface Guidelines — Dark Mode](https://developer.apple.com/design/human-interface-guidelines/dark-mode)
- [Apple Developer Documentation — UI element colors](https://developer.apple.com/documentation/uikit/ui-element-colors)
