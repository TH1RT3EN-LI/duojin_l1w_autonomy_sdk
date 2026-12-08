#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QQuickItem>
#include <QTimer>
#include <QPointer>
#include <QVideoFrame>
#include <QVideoSink>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <cstddef>
#include <cstdint>

class RtspDecoder;

class RtspStreamItem : public QQuickItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(QUrl hardwareSource READ hardwareSource WRITE setHardwareSource NOTIFY hardwareSourceChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY frameChanged)
    Q_PROPERTY(bool hardwareActive READ hardwareActive NOTIFY frameChanged)
    Q_PROPERTY(QVideoSink* videoSink READ videoSink WRITE setVideoSink NOTIFY videoSinkChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)

public:
    explicit RtspStreamItem(QQuickItem *parent = nullptr);
    ~RtspStreamItem() override;

    QSGNode *updatePaintNode(QSGNode *node, UpdatePaintNodeData *data) override;

    QUrl source() const { return m_source; }
    QUrl hardwareSource() const { return m_hardwareSource; }
    bool running() const { return m_running; }
    bool hasFrame() const { return m_hardwareHasFrame || !m_frame.isNull(); }
    bool hardwareActive() const { return m_hardwareHasFrame; }
    QVideoSink *videoSink() const { return m_videoSink.data(); }
    QString errorString() const { return m_errorString; }

    void setSource(const QUrl &source);
    void setHardwareSource(const QUrl &source);
    void setVideoSink(QVideoSink *sink);
    void setRunning(bool running);

#ifdef Q_OS_ANDROID
    // Called only while the JNI registry lock protects this object's lifetime.
    void acceptHardwareFrame(int width, int height,
        const std::uint8_t *y, std::size_t ySize, int yRow, int yPixel,
        const std::uint8_t *u, std::size_t uSize, int uRow, int uPixel,
        const std::uint8_t *v, std::size_t vSize, int vRow, int vPixel);
#endif

signals:
    void sourceChanged();
    void hardwareSourceChanged();
    void videoSinkChanged();
    void runningChanged();
    void frameChanged();
    void errorChanged();

private:
    void startPlayback();
    void startWorker();
    void stopHardware();
    void stopWorker();
    void deliverHardwareFrame(QVideoFrame frame, quint64 generation);
    void recordDeliveredFrame();
    void clearFrame();
    void setError(const QString &error);

    QTimer m_staleTimer;
    QTimer m_hardwareStartupTimer;
    QElapsedTimer m_frameClock;
    QElapsedTimer m_deliveryClock;
    int m_deliveredFrames = 0;
    QUrl m_source;
    QUrl m_hardwareSource;
    quint64 m_hardwareToken = 0;
    QPointer<QVideoSink> m_videoSink;
    bool m_hardwareHasFrame = false;
    QImage m_frame;
    QString m_errorString;
    RtspDecoder *m_worker = nullptr;
    bool m_restartDecoder = false;
    std::atomic_bool m_framePending{false};
    std::atomic<quint64> m_generation{0};
    bool m_running = false;
};
