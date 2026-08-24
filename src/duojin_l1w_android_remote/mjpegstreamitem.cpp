#include "mjpegstreamitem.h"

#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPainter>
#include <QtConcurrent/QtConcurrentRun>

#include <algorithm>
#include <utility>

namespace {

constexpr qsizetype maximumBufferBytes = 4 * 1024 * 1024;
const QByteArray jpegStart = QByteArray::fromHex("ffd8");
const QByteArray jpegEnd = QByteArray::fromHex("ffd9");

} // namespace

MjpegStreamItem::MjpegStreamItem(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setAntialiasing(false);
    setOpaquePainting(true);
    m_decodePool.setMaxThreadCount(1);
    m_reconnectTimer.setSingleShot(true);
    m_reconnectTimer.setInterval(1000);
    connect(&m_reconnectTimer, &QTimer::timeout,
            this, &MjpegStreamItem::startRequest);
    m_staleTimer.setInterval(250);
    connect(&m_staleTimer, &QTimer::timeout, this, [this] {
        if (!m_running || !m_frameClock.isValid() || m_frameClock.elapsed() <= 1500
            || m_frame.isNull()) {
            return;
        }
        m_frame = {};
        setError(tr("视频流已中断"));
        emit frameChanged();
        update();
    });
}

MjpegStreamItem::~MjpegStreamItem()
{
    m_running = false;
    ++m_decodeGeneration;
    m_pendingJpeg.clear();
    stopRequest();
    m_decodePool.waitForDone();
}

void MjpegStreamItem::paint(QPainter *painter)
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

void MjpegStreamItem::setSource(const QUrl &source)
{
    if (m_source == source)
        return;
    ++m_decodeGeneration;
    m_pendingJpeg.clear();
    stopRequest();
    const bool hadFrame = !m_frame.isNull();
    m_frame = {};
    m_source = source;
    emit sourceChanged();
    if (hadFrame)
        emit frameChanged();
    update();
    if (m_running)
        startRequest();
}

void MjpegStreamItem::setRunning(bool running)
{
    if (m_running == running)
        return;
    m_running = running;
    emit runningChanged();
    if (running) {
        m_staleTimer.start();
        startRequest();
    } else {
        ++m_decodeGeneration;
        m_pendingJpeg.clear();
        m_staleTimer.stop();
        m_frameClock.invalidate();
        stopRequest();
        const bool hadFrame = !m_frame.isNull();
        m_frame = {};
        if (hadFrame)
            emit frameChanged();
        update();
    }
}

void MjpegStreamItem::startRequest()
{
    if (!m_running || !m_source.isValid() || m_source.isEmpty() || m_reply)
        return;
    m_buffer.clear();
    setError({});
    QNetworkRequest request(m_source);
    request.setRawHeader("Accept", "multipart/x-mixed-replace,image/jpeg");
    request.setAttribute(QNetworkRequest::CacheLoadControlAttribute,
                         QNetworkRequest::AlwaysNetwork);
    m_reply = m_network.get(request);
    connect(m_reply, &QNetworkReply::readyRead, this, [this] {
        if (!m_reply)
            return;
        m_buffer += m_reply->readAll();
        if (m_buffer.size() > maximumBufferBytes) {
            const qsizetype start = m_buffer.lastIndexOf(jpegStart);
            m_buffer = start >= 0 ? m_buffer.mid(start) : QByteArray();
        }
        consumeFrames();
    });
    connect(m_reply, &QNetworkReply::errorOccurred, this,
            [this](QNetworkReply::NetworkError) {
                if (m_reply)
                    setError(m_reply->errorString());
            });
    connect(m_reply, &QNetworkReply::finished, this, [this] {
        if (!m_reply)
            return;
        m_reply->deleteLater();
        m_reply = nullptr;
        scheduleReconnect();
    });
}

void MjpegStreamItem::stopRequest()
{
    m_reconnectTimer.stop();
    m_buffer.clear();
    if (m_reply) {
        disconnect(m_reply, nullptr, this, nullptr);
        m_reply->abort();
        m_reply->deleteLater();
        m_reply = nullptr;
    }
}

void MjpegStreamItem::consumeFrames()
{
    QByteArray newest;
    while (true) {
        const qsizetype start = m_buffer.indexOf(jpegStart);
        if (start < 0) {
            if (m_buffer.size() > 1)
                m_buffer = m_buffer.right(1);
            break;
        }
        const qsizetype end = m_buffer.indexOf(jpegEnd, start + jpegStart.size());
        if (end < 0) {
            if (start > 0)
                m_buffer.remove(0, start);
            break;
        }
        const qsizetype length = end + jpegEnd.size() - start;
        newest = m_buffer.mid(start, length);
        m_buffer.remove(0, end + jpegEnd.size());
    }
    if (newest.isEmpty())
        return;
    queueDecode(std::move(newest));
}

void MjpegStreamItem::queueDecode(QByteArray jpeg)
{
    if (jpeg.isEmpty() || !m_running)
        return;
    m_pendingJpeg = std::move(jpeg);
    if (m_decodeBusy)
        return;

    m_decodeBusy = true;
    QByteArray next = std::move(m_pendingJpeg);
    const quint64 generation = m_decodeGeneration;
    (void)QtConcurrent::run(&m_decodePool,
                            [this, next = std::move(next), generation]() mutable {
        QImage decoded = QImage::fromData(next, "JPEG");
        QMetaObject::invokeMethod(this,
                                  [this, decoded = std::move(decoded), generation]() mutable {
            if (generation == m_decodeGeneration && m_running && !decoded.isNull()) {
                const bool firstFrame = m_frame.isNull();
                m_frame = std::move(decoded);
                m_frameClock.restart();
                setError({});
                if (firstFrame)
                    emit frameChanged();
                update();
            }
            m_decodeBusy = false;
            if (!m_pendingJpeg.isEmpty())
                queueDecode(std::move(m_pendingJpeg));
        }, Qt::QueuedConnection);
    });
}

void MjpegStreamItem::setError(const QString &error)
{
    if (m_errorString == error)
        return;
    m_errorString = error;
    emit errorChanged();
}

void MjpegStreamItem::scheduleReconnect()
{
    if (m_running && !m_reconnectTimer.isActive())
        m_reconnectTimer.start();
}
