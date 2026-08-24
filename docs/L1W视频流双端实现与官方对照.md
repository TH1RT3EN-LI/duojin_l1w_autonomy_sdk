# L1W 视频流双端实现与官方对照

本文只描述显示用途的视频链路。视频不得作为运动闭环、急停或避障的唯一输入。

## 1. 已确认的官方接口边界

厂商 Linux SDK 的视频文档给出的本体相机入口为：

```text
rtsp://<robot-ip>:8554/test
```

文档中的 GStreamer 示例使用 `rtph264depay`，因此可确认该入口发布 RTP/H.264。
文档给出了 FFmpeg、GStreamer、VLC 和 OpenCV 的拉流示例，但没有提供相机采集、
H.264 编码或 RTSP 服务端源码。因此“官方 SDK 视频部分”的可复用边界是现成的
RTSP 服务，不是一个可嵌入应用的编码器 API。

官方文档建议的低延迟客户端策略是：RTSP/TCP、无缓冲、丢弃落后帧、缩小探测
窗口，并在读取失败后重连。官方 GStreamer 示例的核心管线为：

```text
rtspsrc latency=0
  -> rtph264depay
  -> h264parse
  -> H.264 decoder
  -> display/appsink
```

## 2. Dog Controller 2.5.1 接收端逻辑

以下结论来自已授权设备上的 `com.rzt.roboticdogrc` APK 静态分析，不依赖运行时
注入，也未向机器狗发送控制数据。

### 2.1 地址与持久化

- 普通设备默认狗端地址：`192.168.234.1`。
- 特定 `QUALCOMM` 设备默认地址：`192.168.144.168`。
- 默认视频 URL：`rtsp://<default-ip>:8554/test`。
- URL 保存键：`sp_key_rtsp_stream`，用户设置可以覆盖默认值。
- 默认显示尺寸配置：`1920 x 1080`。

### 2.2 播放生命周期

1. `ControlActivity` 从 `DogConfig.videoUrl` 读取 URL。
2. 旧播放器先执行 `stopPlayback()`、`release(true)`。
3. 新建 `IjkVideoView`，调用 `setVideoPath(videoUrl)`。
4. `setVideoPath()` 将字符串转成 `Uri`，随后进入 `openVideo()`。
5. `openVideo()` 创建播放器、注册 prepared/error/buffering 等监听器、绑定 Surface，
   调用 `setDataSource()` 和 `prepareAsync()`。
6. 控制页调用 `start()`；若仍在准备阶段，目标状态先记为 playing，prepared 回调
   再真正开始解码显示。
7. 重开视频时重新创建播放器，避免沿用已出错的解码状态。

### 2.3 IJK 低延迟参数

APK 中最终生效或明确设置的关键参数如下：

| 参数 | 值 | 作用 |
| --- | ---: | --- |
| `rtsp_transport` | `tcp` | 避免 WLAN 上 RTP/UDP 丢包导致花屏 |
| `fflags` | `nobuffer` | 减少 FFmpeg 输入缓存 |
| `packet-buffering` | `0` | 关闭 IJK 包缓存 |
| `framedrop` | `1` | 解码落后时丢帧而不是累积延迟 |
| `infbuf` | `1` | 允许实时输入不因内部缓冲上限停顿 |
| `max-buffer-size` | `1024` | 压低输入缓冲上限 |
| `min-frames` | `3` | 保留很小的启动帧窗口 |
| `fps` | `30` | 告知播放器目标帧率 |
| `skip_loop_filter` | `48` | 以画质换取低解码开销 |
| `analyzeduration` | `2000000` | 最长分析 2 秒 |
| `flush_packets` | `1` | 及时刷新输入包 |
| `reconnect` | `1` | 允许重连 |
| `timeout` | `10000000` | 10 秒 I/O 超时 |
| `mediacodec` | `0`（最终覆盖值） | 最终选择软件解码路径 |

APK 还写入了 `probsize=4096`。该名称不是 FFmpeg 标准的 `probesize`，按原样记录，
不能假定它实际生效。

## 3. 本项目的双端实现

Retroid Pocket 4 上的 Qt Android 媒体后端对这一路 RTSP 曾出现 `invalid state`。
因此本项目不再把 Qt `MediaPlayer` 用作 RTSP 主路径，而是在 QML 视频项内部使用
精简 FFmpeg 7.1.5 直接拉流。MJPEG 只保留为诊断回退。

### 3.1 掌机原生 RTSP 直连（默认）

`RtspStreamItem` 直接使用 `libavformat`/`libavcodec`/`libswscale`：强制 RTSP/TCP，
设置 `nobuffer`、`low_delay`、`probesize=4096`、两秒分析窗口、零重排队列和十秒
I/O 超时；H.264 解码器使用单线程、低延迟和跳过环路滤波。解码线程持续消费输入，
GUI 尚未接收上一帧时跳过颜色转换，因此不会形成跨线程帧队列。连接失败后每秒重连。

默认入口为：

```text
rtsp://192.168.234.1:8554/test
```

其他非 RTSP、非 MJPEG 媒体 URL 才交给 Qt `MediaPlayer`/`VideoOutput`。

桌面控制台使用独立 GStreamer 接收器：

```text
rtspsrc latency=0 buffer-mode=none
  -> rtph264depay
  -> avdec_h264
  -> I420
  -> appsink max-buffers=1 drop=true sync=false
  -> QVideoSink
```

它只保留一个待交付帧，停止或切换源时通过 generation 丢弃旧管线回调。

### 3.2 MJPEG 诊断回退路径

狗端/RK3588：

```text
原生 RTSP/TCP :8554/test
  -> rtph264depay
  -> h264parse
  -> mppvideodec（硬件 H.264 解码，保留源分辨率）
  -> leaky queue（最多 2 帧）
  -> mppjpegenc（硬件 JPEG，默认质量 55）
  -> 最新完整 JPEG
  -> HTTP multipart /camera.mjpg :46021
```

`l1w_camera_mjpeg_gateway.py` 只在有客户端访问 `/camera.mjpg` 时启动 GStreamer；
断开后终止子进程。服务端扫描 JPEG SOI/EOI，只保存最新完整帧，旧帧不会排队。
HTTP 写超时为 2 秒，源 3 秒没有新帧即关闭连接。`/health` 不会启动相机管线。

掌机端：

```text
QNetworkAccessManager GET /camera.mjpg
  -> 增量接收（最大 4 MiB）
  -> 扫描 JPEG SOI/EOI
  -> 每个读取批次只取最后一张完整帧
  -> 单工作线程 QImage JPEG 解码
  -> GUI 线程交换最新帧
  -> QQuickPaintedItem 等比例显示
```

切换相机、离开遥控页、会话失效或应用停止显示时会中止旧请求并清空画面；连接结束
后 1 秒重连。超过 1.5 秒没有新帧时清除冻结画面并显示“视频流已中断”。视频连接
与运动控制链路相互独立，视频失败不会改变安全状态或放宽控制门禁。

## 4. 两种实现的取舍

| 项目 | 官方 App 直拉 RTSP | 本项目默认直拉 RTSP | MJPEG 回退 |
| --- | --- | --- | --- |
| WLAN 编码 | H.264 | H.264 | MJPEG |
| WLAN 带宽 | 低 | 低 | 较高 |
| 掌机解码 | IJK/FFmpeg 软件解码 | 精简 FFmpeg 软件解码 | Qt C++ JPEG 工作线程 |
| 传输 | RTSP/TCP | RTSP/TCP | RTSP/TCP（狗端内部）+ HTTP/TCP（掌机） |
| 延迟控制 | IJK 丢帧/无缓存 | FFmpeg 无缓冲、持续消费、单待显示帧 | 双端 latest-frame、leaky queue |
| Android 兼容性 | 依赖捆绑 IJK 原生库 | 自建可审计 FFmpeg 静态库 | 不依赖 Android RTSP 媒体后端 |
| 机器人侧开销 | 原生服务之外几乎没有 | 原生服务之外几乎没有 | 一路硬件解码和硬件 JPEG 编码 |

本项目没有复制官方 APK 内的二进制库。兼容路径复用了厂商公开的 RTSP 接口，
并以独立、可审计的 GStreamer/Qt 实现完成互操作。

## 5. 部署与验证

默认部署只需安装掌机 APK，直接访问 `rtsp://192.168.234.1:8554/test`，机器人侧
沿用厂商已有 RTSP 服务，不需要部署本项目的视频进程。

仅在排查 RTSP 兼容性时，才在 RK3588 安装可选 MJPEG 网关；其回退入口为：

```text
http://192.168.234.1:46021/camera.mjpg
```

验证顺序：

1. `ss -lntp | grep 8554`，确认原生 RTSP 服务已监听。
2. 使用厂商文档中的 `ffplay -rtsp_transport tcp ...` 验证原始流。
3. 启动 `duojin-l1w-camera-mjpeg.service`，访问 `/health`；此时 `streaming=false`。
4. 打开 `/camera.mjpg`，确认 `streaming=true`，并提取首个 JPEG 验证尺寸和 JPEG
   magic `ff d8 ... ff d9`。
5. 在掌机切换页面和相机，确认旧 TCP 连接立即关闭、狗端 GStreamer 子进程退出。
6. 断开并恢复 Wi-Fi，验证 1 秒级重连、冻结画面清除和新首帧恢复。
7. 实机记录端到端延迟、CPU、温度和 WLAN 带宽；若 MJPEG 带宽过高，先降低网关
   FPS 或 JPEG 质量，不要在掌机端增加帧队列。

2026-08-23 实机读取到掌机已连接 `XG03-64T041`，地址 `192.168.234.15/24`，
并已通过 USB 增量安装签名 APK；但 `192.168.234.1:8554` 当时未监听，因此没有
启动控制应用，真实首帧与延迟验收仍需在机器狗视频服务启动且现场确认安全后完成。
