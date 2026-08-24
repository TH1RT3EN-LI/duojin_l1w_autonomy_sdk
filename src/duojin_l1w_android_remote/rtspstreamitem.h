#pragma once

#include <QElapsedTimer>
#include <QImage>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

#include <atomic>
#include <thread>

class RtspStreamItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY frameChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)

public:
    explicit RtspStreamItem(QQuickItem *parent = nullptr);
    ~RtspStreamItem() override;

    void paint(QPainter *painter) override;

    QUrl source() const { return m_source; }
    bool running() const { return m_running; }
    bool hasFrame() const { return !m_frame.isNull(); }
    QString errorString() const { return m_errorString; }

    void setSource(const QUrl &source);
    void setRunning(bool running);

signals:
    void sourceChanged();
    void runningChanged();
    void frameChanged();
    void errorChanged();

private:
    void startWorker();
    void stopWorker();
    void workerLoop(QString source, quint64 generation);
    QString receiveSession(const QString &source, quint64 generation);
    void deliverFrame(QImage frame, quint64 generation);
    void postError(QString error, quint64 generation);
    void clearFrame();
    void setError(const QString &error);

    QTimer m_staleTimer;
    QElapsedTimer m_frameClock;
    QUrl m_source;
    QImage m_frame;
    QString m_errorString;
    std::thread m_worker;
    std::atomic_bool m_stopRequested{false};
    std::atomic_bool m_framePending{false};
    std::atomic<quint64> m_generation{0};
    bool m_running = false;
};
