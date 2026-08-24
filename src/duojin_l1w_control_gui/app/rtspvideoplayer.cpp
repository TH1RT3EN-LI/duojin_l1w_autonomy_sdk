#include "rtspvideoplayer.h"

#include <QMetaObject>
#include <QVideoFrame>
#include <QVideoFrameFormat>

#include <algorithm>
#include <cstring>
#include <memory>
#include <mutex>

#include <gst/video/video.h>

namespace {

constexpr int busPollIntervalMs = 15;

void initializeGStreamer()
{
    static std::once_flag initialized;
    std::call_once(initialized, [] { gst_init(nullptr, nullptr); });
}

GstElement *makeElement(const char *factory, const char *name)
{
    return gst_element_factory_make(factory, name);
}

} // namespace

RtspVideoPlayer::RtspVideoPlayer(QObject *parent)
    : QObject(parent)
{
    initializeGStreamer();
    m_busTimer.setInterval(busPollIntervalMs);
    m_busTimer.setTimerType(Qt::PreciseTimer);
    connect(&m_busTimer, &QTimer::timeout, this, &RtspVideoPlayer::processBusMessages);
}

RtspVideoPlayer::~RtspVideoPlayer()
{
    releasePipeline();
}

void RtspVideoPlayer::setSource(const QUrl &source)
{
    if (m_source == source)
        return;

    const bool restart = m_playing;
    if (m_pipeline)
        releasePipeline();
    m_source = source;
    emit sourceChanged();
    if (restart && !m_source.isEmpty())
        play();
}

void RtspVideoPlayer::setVideoSink(QVideoSink *videoSink)
{
    if (m_videoSink == videoSink)
        return;
    m_videoSink = videoSink;
    emit videoSinkChanged();
}

void RtspVideoPlayer::play()
{
    if (m_source.isEmpty())
        return;

    releasePipeline();

    QString errorMessage;
    if (!createPipeline(&errorMessage)) {
        emit errorOccurred(errorMessage);
        return;
    }

    const GstStateChangeReturn result = gst_element_set_state(m_pipeline, GST_STATE_PLAYING);
    if (result == GST_STATE_CHANGE_FAILURE) {
        releasePipeline();
        emit errorOccurred(QStringLiteral("无法启动低延迟视频管线"));
        return;
    }

    setPlaying(true);
    m_busTimer.start();
}

void RtspVideoPlayer::stop()
{
    releasePipeline();
}

bool RtspVideoPlayer::createPipeline(QString *errorMessage)
{
    GstElement *source = makeElement("rtspsrc", "rtsp-source");
    GstElement *depay = makeElement("rtph264depay", "h264-depay");
    GstElement *decoder = makeElement("avdec_h264", "h264-decoder");
    GstElement *capsFilter = makeElement("capsfilter", "video-format");
    GstElement *appSink = makeElement("appsink", "qt-video-sink");
    m_pipeline = gst_pipeline_new("low-latency-rtsp");

    if (!m_pipeline || !source || !depay || !decoder
        || !capsFilter || !appSink) {
        if (errorMessage)
            *errorMessage = QStringLiteral("缺少 GStreamer H.264 解码组件");
        for (GstElement *element : {source, depay, decoder, capsFilter, appSink}) {
            if (element)
                gst_object_unref(element);
        }
        if (m_pipeline)
            gst_object_unref(m_pipeline);
        m_pipeline = nullptr;
        return false;
    }

    const QByteArray location = m_source.toString(QUrl::FullyEncoded).toUtf8();
    g_object_set(source,
                 "location", location.constData(),
                 "latency", 0u,
                 "drop-on-latency", TRUE,
                 "do-retransmission", FALSE,
                 nullptr);
    gst_util_set_object_arg(G_OBJECT(source), "protocols", "udp");
    gst_util_set_object_arg(G_OBJECT(source), "buffer-mode", "none");

    // Frame threading can retain decoded pictures. One decoder thread has the
    // shortest pipeline on this 1080p30 stream, which has no B-frames.
    g_object_set(decoder, "max-threads", 1, nullptr);

    GstCaps *outputCaps = gst_caps_new_simple("video/x-raw",
                                               "format", G_TYPE_STRING, "I420",
                                               nullptr);
    g_object_set(capsFilter, "caps", outputCaps, nullptr);
    gst_caps_unref(outputCaps);

    g_object_set(appSink,
                 "emit-signals", TRUE,
                 "max-buffers", 1u,
                 "drop", TRUE,
                 "sync", FALSE,
                 "enable-last-sample", FALSE,
                 nullptr);

    gst_bin_add_many(GST_BIN(m_pipeline), source, depay, decoder,
                     capsFilter, appSink, nullptr);
    if (!gst_element_link_many(depay, decoder, capsFilter, appSink, nullptr)) {
        if (errorMessage)
            *errorMessage = QStringLiteral("无法连接 GStreamer 视频解码组件");
        releasePipeline();
        return false;
    }

    g_signal_connect(source, "pad-added", G_CALLBACK(sourcePadAdded), depay);
    g_signal_connect(appSink, "new-sample", G_CALLBACK(newSample), this);
    m_bus = gst_element_get_bus(m_pipeline);
    return true;
}

void RtspVideoPlayer::sourcePadAdded(GstElement *, GstPad *pad, gpointer userData)
{
    GstElement *depay = GST_ELEMENT(userData);
    GstPad *sinkPad = gst_element_get_static_pad(depay, "sink");
    if (!sinkPad || gst_pad_is_linked(sinkPad)) {
        if (sinkPad)
            gst_object_unref(sinkPad);
        return;
    }

    GstCaps *caps = gst_pad_get_current_caps(pad);
    if (!caps)
        caps = gst_pad_query_caps(pad, nullptr);

    bool isH264Video = false;
    if (caps && gst_caps_get_size(caps) > 0) {
        const GstStructure *structure = gst_caps_get_structure(caps, 0);
        const char *media = gst_structure_get_string(structure, "media");
        const char *encoding = gst_structure_get_string(structure, "encoding-name");
        isH264Video = media && encoding
            && g_ascii_strcasecmp(media, "video") == 0
            && g_ascii_strcasecmp(encoding, "H264") == 0;
    }

    if (isH264Video)
        gst_pad_link(pad, sinkPad);
    if (caps)
        gst_caps_unref(caps);
    gst_object_unref(sinkPad);
}

GstFlowReturn RtspVideoPlayer::newSample(GstAppSink *sink, gpointer userData)
{
    auto *player = static_cast<RtspVideoPlayer *>(userData);
    GstSample *sample = gst_app_sink_pull_sample(sink);
    if (!sample)
        return GST_FLOW_EOS;

    if (player->m_framePending.exchange(true, std::memory_order_acq_rel)) {
        gst_sample_unref(sample);
        return GST_FLOW_OK;
    }

    const quint64 generation = player->m_generation.load(std::memory_order_acquire);
    auto retainedSample = std::shared_ptr<GstSample>(sample, gst_sample_unref);
    QMetaObject::invokeMethod(
        player,
        [player, retainedSample = std::move(retainedSample), generation] {
            player->deliverSample(retainedSample.get(), generation);
            player->m_framePending.store(false, std::memory_order_release);
        },
        Qt::QueuedConnection);
    return GST_FLOW_OK;
}

void RtspVideoPlayer::deliverSample(GstSample *sample, quint64 generation)
{
    if (generation != m_generation.load(std::memory_order_acquire) || !m_videoSink)
        return;

    GstCaps *caps = gst_sample_get_caps(sample);
    GstBuffer *buffer = gst_sample_get_buffer(sample);
    GstVideoInfo info;
    gst_video_info_init(&info);
    if (!caps || !buffer || !gst_video_info_from_caps(&info, caps))
        return;

    GstVideoFrame sourceFrame;
    if (!gst_video_frame_map(&sourceFrame, &info, buffer, GST_MAP_READ))
        return;

    const int width = static_cast<int>(GST_VIDEO_INFO_WIDTH(&info));
    const int height = static_cast<int>(GST_VIDEO_INFO_HEIGHT(&info));
    QVideoFrameFormat format(QSize(width, height), QVideoFrameFormat::Format_YUV420P);
    format.setYCbCrColorSpace(QVideoFrameFormat::YCbCr_BT709);
    QVideoFrame frame(format);
    if (!frame.map(QVideoFrame::WriteOnly)) {
        gst_video_frame_unmap(&sourceFrame);
        return;
    }

    for (int plane = 0; plane < 3; ++plane) {
        const int planeWidth = plane == 0 ? width : (width + 1) / 2;
        const int planeHeight = plane == 0 ? height : (height + 1) / 2;
        const auto *sourceBits = static_cast<const uchar *>(
            GST_VIDEO_FRAME_PLANE_DATA(&sourceFrame, plane));
        const int sourceStride = GST_VIDEO_FRAME_PLANE_STRIDE(&sourceFrame, plane);
        uchar *destinationBits = frame.bits(plane);
        const int destinationStride = frame.bytesPerLine(plane);
        const int bytesPerRow = std::min({planeWidth, sourceStride, destinationStride});
        for (int row = 0; row < planeHeight; ++row) {
            std::memcpy(destinationBits + row * destinationStride,
                        sourceBits + row * sourceStride,
                        static_cast<size_t>(bytesPerRow));
        }
    }

    frame.unmap();
    gst_video_frame_unmap(&sourceFrame);
    m_videoSink->setVideoFrame(frame);
    setHasVideo(true);
}

void RtspVideoPlayer::processBusMessages()
{
    if (!m_bus)
        return;

    bool fatalError = false;
    bool reachedEnd = false;
    QString errorText;
    while (GstMessage *message = gst_bus_pop(m_bus)) {
        switch (GST_MESSAGE_TYPE(message)) {
        case GST_MESSAGE_ERROR: {
            GError *error = nullptr;
            gchar *debug = nullptr;
            gst_message_parse_error(message, &error, &debug);
            errorText = error && error->message
                ? QString::fromUtf8(error->message)
                : QStringLiteral("视频流播放失败");
            if (error)
                g_error_free(error);
            g_free(debug);
            fatalError = true;
            break;
        }
        case GST_MESSAGE_EOS:
            reachedEnd = true;
            break;
        case GST_MESSAGE_LATENCY:
            gst_bin_recalculate_latency(GST_BIN(m_pipeline));
            break;
        default:
            break;
        }
        gst_message_unref(message);
        if (fatalError || reachedEnd)
            break;
    }

    if (fatalError) {
        releasePipeline();
        emit errorOccurred(errorText);
    } else if (reachedEnd) {
        releasePipeline();
        emit endOfStream();
    }
}

void RtspVideoPlayer::setPlaying(bool playing)
{
    if (m_playing == playing)
        return;
    m_playing = playing;
    emit playingChanged();
}

void RtspVideoPlayer::setHasVideo(bool hasVideo)
{
    if (m_hasVideo == hasVideo)
        return;
    m_hasVideo = hasVideo;
    emit hasVideoChanged();
}

void RtspVideoPlayer::releasePipeline()
{
    m_busTimer.stop();
    m_generation.fetch_add(1, std::memory_order_acq_rel);
    if (m_pipeline)
        gst_element_set_state(m_pipeline, GST_STATE_NULL);
    if (m_bus) {
        gst_object_unref(m_bus);
        m_bus = nullptr;
    }
    if (m_pipeline) {
        gst_object_unref(m_pipeline);
        m_pipeline = nullptr;
    }
    if (m_videoSink)
        m_videoSink->setVideoFrame(QVideoFrame());
    setHasVideo(false);
    setPlaying(false);
}
