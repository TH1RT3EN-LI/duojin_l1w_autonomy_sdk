#include "rtspstreamitem.h"

#include <QMetaObject>
#include <QDebug>
#include <QSemaphore>
#include <QThread>
#include <QQuickWindow>
#include <QSGSimpleTextureNode>
#include <QSGTexture>
#include <QVideoFrameFormat>
#include <cstring>
#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <jni.h>
#include <unordered_map>
#include <vector>
#endif

#include <algorithm>
#include <cstdint>
#include <mutex>
#include <utility>

#ifdef DUOJIN_HAS_FFMPEG
extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/error.h>
#include <libavutil/time.h>
#include <libswscale/swscale.h>
}
#endif


namespace {

#if defined(Q_OS_ANDROID) && defined(DUOJIN_HAS_FFMPEG)
std::mutex hardwareMutex;
std::unordered_map<quint64, RtspStreamItem *> hardwarePlayers;
std::atomic<quint64> nextHardwareToken{1};
#endif

#ifdef DUOJIN_HAS_FFMPEG
constexpr std::int64_t ioTimeoutUs = 10'000'000;

struct InterruptState
{
    std::atomic_bool *stopRequested = nullptr;
    std::atomic<std::int64_t> deadlineUs{0};
};

int interruptIo(void *opaque)
{
    auto *state = static_cast<InterruptState *>(opaque);
    if (!state || (state->stopRequested && state->stopRequested->load()))
        return 1;
    const auto deadline = state->deadlineUs.load();
    return deadline > 0 && av_gettime_relative() >= deadline;
}

void renewDeadline(InterruptState *state)
{
    state->deadlineUs.store(av_gettime_relative() + ioTimeoutUs);
}

QString ffmpegError(int code, const QString &operation)
{
    char buffer[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(code, buffer, sizeof(buffer));
    return QStringLiteral("%1：%2").arg(operation, QString::fromUtf8(buffer));
}

struct SessionResources
{
    AVFormatContext *format = nullptr;
    AVCodecContext *decoder = nullptr;
    AVPacket *packet = nullptr;
    AVFrame *frame = nullptr;
    SwsContext *scaler = nullptr;

    ~SessionResources()
    {
        sws_freeContext(scaler);
        av_frame_free(&frame);
        av_packet_free(&packet);
        avcodec_free_context(&decoder);
        avformat_close_input(&format);
    }
};
#endif

} // namespace

// A retiring decoder owns its FFmpeg session until all network I/O unwinds.
// Its queued signals disconnect automatically when the video item is destroyed.
class RtspDecoder final : public QThread
{
    Q_OBJECT

public:
    explicit RtspDecoder(QString source) : m_source(std::move(source)) {}
    void cancel() {
        m_stopRequested.store(true);
        m_wakeRetry.release();
    }
    void frameConsumed() { m_framePending.store(false); }

signals:
    void decoded(QImage image);
    void failed(QString error);

private:
    void run() override;
    QString receiveSession();
    const QString m_source;
    std::atomic_bool m_stopRequested{false};
    std::atomic_bool m_framePending{false};
    QSemaphore m_wakeRetry;
};

RtspStreamItem::RtspStreamItem(QQuickItem *parent)
    : QQuickItem(parent)
{
    setFlag(QQuickItem::ItemHasContents, true);
    m_hardwareStartupTimer.setSingleShot(true);
    connect(&m_hardwareStartupTimer, &QTimer::timeout, this, [this] {
        if (m_running && m_hardwareToken && !m_frameClock.isValid()) {
            stopWorker();
            startWorker();
        }
    });
    m_staleTimer.setInterval(250);
    connect(&m_staleTimer, &QTimer::timeout, this, [this] {
        if (!m_running || !m_frameClock.isValid() || m_frameClock.elapsed() <= 1500
            || !hasFrame()) {
            return;
        }
        clearFrame();
        setError(tr("视频流已中断"));
        if (m_hardwareToken) {
            stopWorker();
            startPlayback();
        }
    });
}

RtspStreamItem::~RtspStreamItem()
{
    m_running = false;
    stopWorker();
}

QSGNode *RtspStreamItem::updatePaintNode(QSGNode *oldNode, UpdatePaintNodeData *)
{
    auto *node = static_cast<QSGSimpleTextureNode *>(oldNode);
    if (m_frame.isNull() || !window()) {
        delete node;
        return nullptr;
    }
    if (!node) {
        node = new QSGSimpleTextureNode;
        node->setOwnsTexture(true);
        node->setFiltering(QSGTexture::Linear);
    }
    QSGTexture *texture = window()->createTextureFromImage(m_frame);
    if (!texture)
        return node;
    node->setTexture(texture);
    const QSizeF targetSize = m_frame.size().scaled(
        boundingRect().size().toSize(), Qt::KeepAspectRatio);
    node->setRect(QRectF((width() - targetSize.width()) * 0.5,
                         (height() - targetSize.height()) * 0.5,
                         targetSize.width(), targetSize.height()));
    return node;
}

void RtspStreamItem::setSource(const QUrl &source)
{
    if (m_source == source)
        return;
    stopWorker();
    m_source = source;
    clearFrame();
    setError({});
    emit sourceChanged();
    if (m_running)
        startPlayback();
}

void RtspStreamItem::setHardwareSource(const QUrl &source)
{
    if (m_hardwareSource == source)
        return;
    m_hardwareSource = source;
    emit hardwareSourceChanged();
    if (m_running) {
        stopWorker();
        clearFrame();
        startPlayback();
    }
}

void RtspStreamItem::setVideoSink(QVideoSink *sink)
{
    if (m_videoSink == sink)
        return;
    m_videoSink = sink;
    emit videoSinkChanged();
}

void RtspStreamItem::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    emit runningChanged();
    if (running) {
        m_staleTimer.start();
        startPlayback();
    } else {
        m_staleTimer.stop();
        stopWorker();
        clearFrame();
        setError({});
    }
}

void RtspStreamItem::startPlayback()
{
    if (!m_running || m_source.isEmpty())
        return;
#if defined(Q_OS_ANDROID) && defined(DUOJIN_HAS_FFMPEG)
    m_generation.fetch_add(1);
    const quint64 token = nextHardwareToken.fetch_add(1);
    {
        std::lock_guard lock(hardwareMutex);
        m_hardwareToken = token;
        hardwarePlayers[token] = this;
    }
    const QUrl actualSource = m_hardwareSource.isEmpty() ? m_source : m_hardwareSource;
    const QJniObject url = QJniObject::fromString(actualSource.toString(QUrl::FullyEncoded));
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/NativeRtspPlayer", "start",
                                      "(Ljava/lang/String;J)V", url.object<jstring>(), jlong(token));
    m_hardwareStartupTimer.start(6000);
#else
    startWorker();
#endif
}

void RtspStreamItem::startWorker()
{
    if (!m_running || m_source.isEmpty())
        return;
    if (m_worker) {
        m_restartDecoder = true;
        return;
    }
    const quint64 generation = ++m_generation;
    auto *worker = new RtspDecoder(m_source.toString(QUrl::FullyEncoded));
    m_worker = worker;
    connect(worker, &RtspDecoder::decoded, this, [this, worker, generation](QImage image) {
        if (m_running && generation == m_generation.load()) {
            const bool firstFrame = m_frame.isNull();
            m_frame = std::move(image);
            m_frameClock.restart();
            recordDeliveredFrame();
            setError({});
            if (firstFrame)
                emit frameChanged();
            update();
        }
        worker->frameConsumed();
    }, Qt::QueuedConnection);
    connect(worker, &RtspDecoder::failed, this, [this, generation](const QString &error) {
        if (m_running && generation == m_generation.load())
            setError(error);
    }, Qt::QueuedConnection);
    connect(worker, &QThread::finished, this, [this] {
        m_worker = nullptr;
        if (std::exchange(m_restartDecoder, false))
            startWorker();
    }, Qt::QueuedConnection);
    connect(worker, &QThread::finished, worker, &QObject::deleteLater);
    worker->start();
}

void RtspStreamItem::stopWorker()
{
    stopHardware();
    ++m_generation;
    m_restartDecoder = false;
    if (m_worker)
        m_worker->cancel();
    m_framePending.store(false);
    m_frameClock.invalidate();
    m_deliveryClock.invalidate();
    m_deliveredFrames = 0;
}

void RtspStreamItem::stopHardware()
{
    m_hardwareStartupTimer.stop();
#if defined(Q_OS_ANDROID) && defined(DUOJIN_HAS_FFMPEG)
    const quint64 token = m_hardwareToken;
    {
        std::lock_guard lock(hardwareMutex);
        if (token)
            hardwarePlayers.erase(token);
        m_hardwareToken = 0;
    }
    if (token)
        QJniObject::callStaticMethod<void>("com/duojin/l1wremote/NativeRtspPlayer", "stop", "(J)V", jlong(token));
#endif
}

#if defined(Q_OS_ANDROID) && defined(DUOJIN_HAS_FFMPEG)
void RtspStreamItem::acceptHardwareFrame(int width, int height,
    const std::uint8_t *y, std::size_t ySize, int yRow, int yPixel,
    const std::uint8_t *u, std::size_t uSize, int uRow, int uPixel,
    const std::uint8_t *v, std::size_t vSize, int vRow, int vPixel)
{
    if (m_framePending.load() || width <= 0 || height <= 0
        || width > 8192 || height > 8192 || !y || !u || !v || yPixel != 1)
        return;
    const int cw = (width + 1) / 2, ch = (height + 1) / 2;
    const auto valid = [](std::size_t size, int rows, int cols, int row, int pixel) {
        return row > 0 && pixel > 0 && rows > 0 && cols > 0
            && std::size_t(row) >= std::size_t(cols - 1) * std::size_t(pixel) + 1
            && std::size_t(rows - 1) * std::size_t(row)
                 + std::size_t(cols - 1) * std::size_t(pixel) + 1 <= size;
    };
    if (!valid(ySize, height, width, yRow, yPixel)
        || !valid(uSize, ch, cw, uRow, uPixel)
        || !valid(vSize, ch, cw, vRow, vPixel))
        return;
    QVideoFrame frame(QVideoFrameFormat(QSize(width, height), QVideoFrameFormat::Format_NV12));
    if (!frame.isValid() || !frame.map(QVideoFrame::WriteOnly))
        return;
    auto *outY = frame.bits(0);
    auto *outUv = frame.bits(1);
    const int outYRow = frame.bytesPerLine(0), outUvRow = frame.bytesPerLine(1);
    if (!outY || !outUv || outYRow < width || outUvRow < 2 * cw) {
        frame.unmap();
        return;
    }
    for (int row = 0; row < height; ++row)
        std::memcpy(outY + std::size_t(row) * outYRow, y + std::size_t(row) * yRow, width);
    const bool interleavedUv = uPixel == 2 && vPixel == 2 && uRow == vRow
        && reinterpret_cast<std::uintptr_t>(u) + 1 == reinterpret_cast<std::uintptr_t>(v);
    for (int row = 0; row < ch; ++row) {
        auto *out = outUv + std::size_t(row) * outUvRow;
        const auto *uIn = u + std::size_t(row) * uRow;
        const auto *vIn = v + std::size_t(row) * vRow;
        // The final interleaved byte is addressed through vIn, not assumed to
        // lie within the capacity reported for the U plane's ByteBuffer.
        if (interleavedUv && std::size_t(row) * uRow + std::size_t(cw) * 2 <= uSize) {
            std::memcpy(out, uIn, std::size_t(cw) * 2);
        } else {
            for (int column = 0; column < cw; ++column) {
                out[2 * column] = uIn[std::size_t(column) * uPixel];
                out[2 * column + 1] = vIn[std::size_t(column) * vPixel];
            }
        }
    }
    frame.unmap();
    deliverHardwareFrame(std::move(frame), m_generation.load());
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_NativeRtspPlayer_nativeFrame(
    JNIEnv *env, jclass, jlong token, jint width, jint height,
    jobject y, jint yRow, jint yPixel, jobject u, jint uRow, jint uPixel,
    jobject v, jint vRow, jint vPixel)
{
    std::lock_guard lock(hardwareMutex);
    const auto it = hardwarePlayers.find(quint64(token));
    if (it == hardwarePlayers.end())
        return;
    const auto size = [env](jobject buffer) -> std::size_t {
        const jlong capacity = env->GetDirectBufferCapacity(buffer);
        return capacity < 0 ? 0 : std::size_t(capacity);
    };
    it->second->acceptHardwareFrame(width, height,
        static_cast<const std::uint8_t *>(env->GetDirectBufferAddress(y)), size(y), yRow, yPixel,
        static_cast<const std::uint8_t *>(env->GetDirectBufferAddress(u)), size(u), uRow, uPixel,
        static_cast<const std::uint8_t *>(env->GetDirectBufferAddress(v)), size(v), vRow, vPixel);
}
#endif

void RtspDecoder::run()
{
#ifdef DUOJIN_HAS_FFMPEG
    static std::once_flag initialized;
    std::call_once(initialized, [] { avformat_network_init(); });
    while (!m_stopRequested.load()) {
        const QString error = receiveSession();
        if (m_stopRequested.load())
            break;
        if (!error.isEmpty())
            emit failed(error);
        m_wakeRetry.tryAcquire(1, 1000);
    }
#else
    emit failed(tr("当前构建未包含 FFmpeg RTSP 接收器"));
#endif
}

QString RtspDecoder::receiveSession()
{
#ifdef DUOJIN_HAS_FFMPEG
    InterruptState interrupt{&m_stopRequested};
    SessionResources resources;
    resources.format = avformat_alloc_context();
    if (!resources.format)
        return tr("无法创建 RTSP 输入上下文");
    resources.format->interrupt_callback = {interruptIo, &interrupt};
    resources.format->flags |= AVFMT_FLAG_NOBUFFER;

    AVDictionary *options = nullptr;
    av_dict_set(&options, "rtsp_transport", "tcp", 0);
    av_dict_set(&options, "fflags", "nobuffer", 0);
    av_dict_set(&options, "flags", "low_delay", 0);
    av_dict_set(&options, "probesize", "4096", 0);
    av_dict_set(&options, "analyzeduration", "2000000", 0);
    av_dict_set(&options, "max_delay", "0", 0);
    av_dict_set(&options, "reorder_queue_size", "0", 0);
    av_dict_set(&options, "timeout", "10000000", 0);

    renewDeadline(&interrupt);
    int result = avformat_open_input(&resources.format, m_source.toUtf8().constData(),
                                     nullptr, &options);
    av_dict_free(&options);
    if (result < 0)
        return ffmpegError(result, tr("无法打开 RTSP 视频流"));

    renewDeadline(&interrupt);
    result = avformat_find_stream_info(resources.format, nullptr);
    if (result < 0)
        return ffmpegError(result, tr("无法读取视频流信息"));

    const AVCodec *codec = nullptr;
    const int streamIndex = av_find_best_stream(resources.format, AVMEDIA_TYPE_VIDEO,
                                                -1, -1, &codec, 0);
    if (streamIndex < 0 || !codec)
        return ffmpegError(streamIndex, tr("视频流中没有可解码画面"));

    resources.decoder = avcodec_alloc_context3(codec);
    if (!resources.decoder)
        return tr("无法创建 H.264 解码器");
    result = avcodec_parameters_to_context(
        resources.decoder, resources.format->streams[streamIndex]->codecpar);
    if (result < 0)
        return ffmpegError(result, tr("无法读取 H.264 参数"));
    resources.decoder->flags |= AV_CODEC_FLAG_LOW_DELAY;
    resources.decoder->skip_loop_filter = AVDISCARD_ALL;
    resources.decoder->thread_count = 1;
    result = avcodec_open2(resources.decoder, codec, nullptr);
    if (result < 0)
        return ffmpegError(result, tr("无法启动 H.264 解码器"));

    resources.packet = av_packet_alloc();
    resources.frame = av_frame_alloc();
    if (!resources.packet || !resources.frame)
        return tr("无法分配视频帧缓冲");

    while (!m_stopRequested.load()) {
        renewDeadline(&interrupt);
        result = av_read_frame(resources.format, resources.packet);
        if (result < 0)
            return result == AVERROR_EXIT && m_stopRequested.load()
                ? QString() : ffmpegError(result, tr("RTSP 视频读取中断"));
        if (resources.packet->stream_index != streamIndex) {
            av_packet_unref(resources.packet);
            continue;
        }

        result = avcodec_send_packet(resources.decoder, resources.packet);
        av_packet_unref(resources.packet);
        if (result < 0 && result != AVERROR(EAGAIN))
            continue;

        while (result >= 0) {
            result = avcodec_receive_frame(resources.decoder, resources.frame);
            if (result == AVERROR(EAGAIN) || result == AVERROR_EOF)
                break;
            if (result < 0) {
                av_frame_unref(resources.frame);
                break;
            }
            if (m_framePending.load() || resources.frame->width <= 0
                || resources.frame->height <= 0 || resources.frame->width > 8192
                || resources.frame->height > 8192) {
                av_frame_unref(resources.frame);
                continue;
            }

            QImage image(resources.frame->width, resources.frame->height,
                         QImage::Format_RGBA8888);
            if (image.isNull())
                return tr("无法分配显示画面");
            resources.scaler = sws_getCachedContext(
                resources.scaler,
                resources.frame->width, resources.frame->height,
                static_cast<AVPixelFormat>(resources.frame->format),
                resources.frame->width, resources.frame->height, AV_PIX_FMT_RGBA,
                SWS_FAST_BILINEAR, nullptr, nullptr, nullptr);
            if (!resources.scaler)
                return tr("无法创建视频颜色转换器");
            std::uint8_t *destination[] = {image.bits(), nullptr, nullptr, nullptr};
            int destinationStride[] = {
                static_cast<int>(image.bytesPerLine()), 0, 0, 0};
            sws_scale(resources.scaler, resources.frame->data,
                      resources.frame->linesize, 0, resources.frame->height,
                      destination, destinationStride);
            av_frame_unref(resources.frame);
            m_framePending.store(true);
            emit decoded(std::move(image));
        }
    }
    return {};
#else
    return tr("当前构建未包含 FFmpeg RTSP 接收器");
#endif
}

void RtspStreamItem::deliverHardwareFrame(QVideoFrame frame, quint64 generation)
{
    if (!frame.isValid() || m_framePending.exchange(true))
        return;
    QMetaObject::invokeMethod(this, [this, frame = std::move(frame), generation]() mutable {
        if (generation == m_generation.load() && m_running && m_videoSink) {
            const bool firstFrame = !hasFrame();
            m_hardwareHasFrame = true;
            m_frameClock.restart();
            recordDeliveredFrame();
            setError({});
            if (firstFrame)
                emit frameChanged();
            m_videoSink->setVideoFrame(frame);
        }
        if (generation == m_generation.load())
            m_framePending.store(false);
    }, Qt::QueuedConnection);
}

void RtspStreamItem::recordDeliveredFrame()
{
    if (!m_deliveryClock.isValid())
        m_deliveryClock.start();
    ++m_deliveredFrames;
    if (m_deliveryClock.elapsed() >= 5000) {
        qInfo().nospace() << "PawVideo delivered_fps="
            << (1000.0 * m_deliveredFrames / m_deliveryClock.elapsed());
        m_deliveredFrames = 0;
        m_deliveryClock.restart();
    }
}

void RtspStreamItem::clearFrame()
{
    const bool hadFrame = hasFrame();
    m_frame = {};
    m_hardwareHasFrame = false;
    if (m_videoSink)
        m_videoSink->setVideoFrame(QVideoFrame());
    if (hadFrame)
        emit frameChanged();
    update();
}

void RtspStreamItem::setError(const QString &error)
{
    if (m_errorString == error)
        return;
    m_errorString = error;
    emit errorChanged();
}

#include "rtspstreamitem.moc"
