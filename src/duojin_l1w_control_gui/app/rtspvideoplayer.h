#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>
#include <QUrl>
#include <QVideoSink>

#include <atomic>

#include <gst/app/gstappsink.h>
#include <gst/gst.h>

class RtspVideoPlayer : public QObject
{
    Q_OBJECT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QVideoSink *videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(bool playing READ playing NOTIFY playingChanged)
    Q_PROPERTY(bool hasVideo READ hasVideo NOTIFY hasVideoChanged)

public:
    explicit RtspVideoPlayer(QObject *parent = nullptr);
    ~RtspVideoPlayer() override;

    QUrl source() const { return m_source; }
    void setSource(const QUrl &source);

    QVideoSink *videoSink() const { return m_videoSink; }
    void setVideoSink(QVideoSink *videoSink);

    bool playing() const { return m_playing; }
    bool hasVideo() const { return m_hasVideo; }

    Q_INVOKABLE void play();
    Q_INVOKABLE void stop();

signals:
    void sourceChanged();
    void videoSinkChanged();
    void playingChanged();
    void hasVideoChanged();
    void errorOccurred(const QString &message);
    void endOfStream();

private:
    static void sourcePadAdded(GstElement *source, GstPad *pad, gpointer userData);
    static GstFlowReturn newSample(GstAppSink *sink, gpointer userData);

    bool createPipeline(QString *errorMessage);
    void processBusMessages();
    void setPlaying(bool playing);
    void setHasVideo(bool hasVideo);
    void releasePipeline();
    void deliverSample(GstSample *sample, quint64 generation);

    QUrl m_source;
    QPointer<QVideoSink> m_videoSink;
    QTimer m_busTimer;
    GstElement *m_pipeline = nullptr;
    GstBus *m_bus = nullptr;
    bool m_playing = false;
    bool m_hasVideo = false;
    std::atomic_bool m_framePending = false;
    std::atomic<quint64> m_generation = 0;
};
