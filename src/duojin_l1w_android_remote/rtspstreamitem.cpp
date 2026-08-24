#include "rtspstreamitem.h"

#include <QMetaObject>
#include <QPainter>

#include <algorithm>
#include <chrono>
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

using namespace std::chrono_literals;

namespace {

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

RtspStreamItem::RtspStreamItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    setOpaquePainting(true);
    m_staleTimer.setInterval(250);
    connect(&m_staleTimer, &QTimer::timeout, this, [this] {
        if (!m_running || !m_frameClock.isValid() || m_frameClock.elapsed() <= 1500
            || m_frame.isNull()) {
            return;
        }
        clearFrame();
        setError(tr("视频流已中断"));
    });
}

RtspStreamItem::~RtspStreamItem()
{
    m_running = false;
    stopWorker();
}

void RtspStreamItem::paint(QPainter *painter)
{
    painter->fillRect(boundingRect(), Qt::black);
    if (m_frame.isNull())
        return;
    const QSizeF targetSize = m_frame.size().scaled(
        boundingRect().size().toSize(), Qt::KeepAspectRatio);
    const QRectF target((width() - targetSize.width()) * 0.5,
                        (height() - targetSize.height()) * 0.5,
                        targetSize.width(), targetSize.height());
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);
    painter->drawImage(target, m_frame);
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
        startWorker();
}

void RtspStreamItem::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    emit runningChanged();
    if (running) {
        m_staleTimer.start();
        startWorker();
    } else {
        m_staleTimer.stop();
        stopWorker();
        clearFrame();
        setError({});
    }
}

void RtspStreamItem::startWorker()
{
    if (!m_running || m_source.isEmpty() || m_worker.joinable())
        return;
    m_stopRequested.store(false);
    const quint64 generation = m_generation.fetch_add(1) + 1;
    const QString source = m_source.toString(QUrl::FullyEncoded);
    m_worker = std::thread([this, source, generation] {
        workerLoop(source, generation);
    });
}

void RtspStreamItem::stopWorker()
{
    m_stopRequested.store(true);
    m_generation.fetch_add(1);
    if (m_worker.joinable())
        m_worker.join();
    m_framePending.store(false);
    m_frameClock.invalidate();
}

void RtspStreamItem::workerLoop(QString source, quint64 generation)
{
#ifdef DUOJIN_HAS_FFMPEG
    static std::once_flag initialized;
    std::call_once(initialized, [] { avformat_network_init(); });
    while (!m_stopRequested.load() && generation == m_generation.load()) {
        const QString error = receiveSession(source, generation);
        if (m_stopRequested.load() || generation != m_generation.load())
            break;
        if (!error.isEmpty())
            postError(error, generation);
        for (int step = 0; step < 10 && !m_stopRequested.load(); ++step)
            std::this_thread::sleep_for(100ms);
    }
#else
    postError(tr("当前构建未包含 FFmpeg RTSP 接收器"), generation);
#endif
}

QString RtspStreamItem::receiveSession(const QString &source, quint64 generation)
{
#ifdef DUOJIN_HAS_FFMPEG
    SessionResources resources;
    InterruptState interrupt{&m_stopRequested};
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
    int result = avformat_open_input(&resources.format, source.toUtf8().constData(),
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

    while (!m_stopRequested.load() && generation == m_generation.load()) {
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
            deliverFrame(std::move(image), generation);
        }
    }
    return {};
#else
    Q_UNUSED(source)
    Q_UNUSED(generation)
    return tr("当前构建未包含 FFmpeg RTSP 接收器");
#endif
}

void RtspStreamItem::deliverFrame(QImage frame, quint64 generation)
{
    if (frame.isNull() || m_framePending.exchange(true))
        return;
    QMetaObject::invokeMethod(this, [this, frame = std::move(frame), generation]() mutable {
        if (generation == m_generation.load() && m_running) {
            const bool firstFrame = m_frame.isNull();
            m_frame = std::move(frame);
            m_frameClock.restart();
            setError({});
            if (firstFrame)
                emit frameChanged();
            update();
        }
        m_framePending.store(false);
    }, Qt::QueuedConnection);
}

void RtspStreamItem::postError(QString error, quint64 generation)
{
    QMetaObject::invokeMethod(this, [this, error = std::move(error), generation] {
        if (generation == m_generation.load() && m_running)
            setError(error);
    }, Qt::QueuedConnection);
}

void RtspStreamItem::clearFrame()
{
    const bool hadFrame = !m_frame.isNull();
    m_frame = {};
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
