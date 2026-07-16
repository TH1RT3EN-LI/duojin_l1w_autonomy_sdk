#include <QGuiApplication>
#include <QEvent>
#include <QQmlApplicationEngine>
#include <QQmlContext>
#include <QQuickStyle>
#include <QResizeEvent>
#include <QTimer>
#include <QWindow>

#include <algorithm>
#include <cmath>

#include "robotcontroller.h"

namespace {

class AspectRatioEnforcer final : public QObject
{
public:
    explicit AspectRatioEnforcer(QWindow *window)
        : QObject(window), m_window(window)
    {
        m_window->setMinimumSize(m_minimumSize);
        m_window->installEventFilter(this);
    }

protected:
    bool eventFilter(QObject *watched, QEvent *event) override
    {
        if (watched != m_window)
            return QObject::eventFilter(watched, event);

        if (event->type() == QEvent::WindowStateChange
            && (m_window->windowState() == Qt::WindowMaximized
                || m_window->windowState() == Qt::WindowFullScreen)) {
            QTimer::singleShot(0, m_window, [this] {
                m_window->setWindowState(Qt::WindowNoState);
                m_window->resize(m_lastValidSize);
            });
            return QObject::eventFilter(watched, event);
        }

        if (event->type() != QEvent::Resize)
            return QObject::eventFilter(watched, event);

        if (m_window->windowState() != Qt::WindowNoState)
            return QObject::eventFilter(watched, event);

        const auto *resizeEvent = static_cast<QResizeEvent *>(event);
        const QSize targetSize = constrainedSize(resizeEvent->size());
        if (targetSize == resizeEvent->size()) {
            m_lastValidSize = targetSize;
            return QObject::eventFilter(watched, event);
        }

        m_pendingSize = targetSize;
        if (!m_resizeQueued) {
            m_resizeQueued = true;
            QTimer::singleShot(0, m_window, [this] {
                m_resizeQueued = false;
                if (m_window->windowState() == Qt::WindowNoState
                    && m_window->size() != m_pendingSize) {
                    m_lastValidSize = m_pendingSize;
                    m_window->resize(m_pendingSize);
                }
            });
        }

        return QObject::eventFilter(watched, event);
    }

private:
    QSize constrainedSize(const QSize &requested) const
    {
        const int requestedWidth = std::max(requested.width(), m_minimumSize.width());
        const int requestedHeight = std::max(requested.height(), m_minimumSize.height());

        QSize fromWidth(requestedWidth,
                        qRound(static_cast<double>(requestedWidth) / m_aspectRatio));
        QSize fromHeight(qRound(static_cast<double>(requestedHeight) * m_aspectRatio),
                         requestedHeight);

        const auto squaredDistance = [&requested](const QSize &candidate) {
            const qint64 dx = candidate.width() - requested.width();
            const qint64 dy = candidate.height() - requested.height();
            return dx * dx + dy * dy;
        };

        QSize result = squaredDistance(fromWidth) <= squaredDistance(fromHeight)
                           ? fromWidth
                           : fromHeight;
        if (result.width() < m_minimumSize.width()
            || result.height() < m_minimumSize.height()) {
            result = m_minimumSize;
        }
        return result;
    }

    QWindow *m_window = nullptr;
    const QSize m_minimumSize = QSize(1120, 700);
    const double m_aspectRatio = 1.6;
    QSize m_pendingSize;
    QSize m_lastValidSize = QSize(1280, 800);
    bool m_resizeQueued = false;
};

} // namespace

int main(int argc, char *argv[])
{
    QGuiApplication::setOrganizationName(QStringLiteral("DuoJin Robotics"));
    QGuiApplication::setOrganizationDomain(QStringLiteral("duojin.local"));
    QGuiApplication::setApplicationName(QStringLiteral("L1W Console"));

    QGuiApplication app(argc, argv);
    QQuickStyle::setStyle(QStringLiteral("Basic"));

    RobotController robotController;
    QQmlApplicationEngine engine;
    engine.rootContext()->setContextProperty(QStringLiteral("robot"), &robotController);

    const QUrl mainUrl(QStringLiteral("qrc:/qml/Main.qml"));
    QObject::connect(
        &engine,
        &QQmlApplicationEngine::objectCreated,
        &app,
        [mainUrl](QObject *object, const QUrl &url) {
            if (!object && url == mainUrl) {
                QCoreApplication::exit(-1);
                return;
            }

            if (url == mainUrl) {
                if (auto *window = qobject_cast<QWindow *>(object))
                    new AspectRatioEnforcer(window);
            }
        },
        Qt::QueuedConnection);

    engine.load(mainUrl);
    return app.exec();
}
