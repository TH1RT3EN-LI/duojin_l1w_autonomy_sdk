#pragma once

#include <QByteArray>
#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QImage>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTimer>
#include <QUrl>
#include <QtQml/qqmlregistration.h>

class QNetworkReply;

class MjpegStreamItem : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT
    Q_PROPERTY(QUrl source READ source WRITE setSource NOTIFY sourceChanged)
    Q_PROPERTY(bool running READ running WRITE setRunning NOTIFY runningChanged)
    Q_PROPERTY(bool hasFrame READ hasFrame NOTIFY frameChanged)
    Q_PROPERTY(QString errorString READ errorString NOTIFY errorChanged)

public:
    explicit MjpegStreamItem(QQuickItem *parent = nullptr);
    ~MjpegStreamItem() override;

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
    void startRequest();
    void stopRequest();
    void consumeFrames();
    void queueDecode(QByteArray jpeg);
    void setError(const QString &error);
    void scheduleReconnect();

    QNetworkAccessManager m_network;
    QPointer<QNetworkReply> m_reply;
    QTimer m_reconnectTimer;
    QTimer m_staleTimer;
    QElapsedTimer m_frameClock;
    QUrl m_source;
    QByteArray m_buffer;
    QImage m_frame;
    QFutureWatcher<QImage> m_decoder;
    QByteArray m_pendingJpeg;
    QString m_errorString;
    quint64 m_decodeGeneration = 0;
    quint64 m_decodingGeneration = 0;
    bool m_decodeBusy = false;
    bool m_running = false;
};
