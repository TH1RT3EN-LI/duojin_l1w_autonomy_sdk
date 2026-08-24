#include "platformbridge.h"

#include <QMetaObject>
#include <QtGlobal>

#include <algorithm>

#ifdef Q_OS_ANDROID
#include <jni.h>
#endif

PlatformBridge *PlatformBridge::s_instance = nullptr;

PlatformBridge::PlatformBridge(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
    m_gamepadWatchdog.setInterval(350);
    m_gamepadWatchdog.setSingleShot(true);
    connect(&m_gamepadWatchdog, &QTimer::timeout, this, [this] {
        if (qFuzzyIsNull(m_leftStickX) && qFuzzyIsNull(m_leftStickY)
            && qFuzzyIsNull(m_rightStickX) && qFuzzyIsNull(m_rightStickY)) {
            return;
        }
        m_leftStickX = m_leftStickY = m_rightStickX = m_rightStickY = 0.0;
        emit gamepadChanged();
    });
}

PlatformBridge::~PlatformBridge()
{
    if (s_instance == this)
        s_instance = nullptr;
}

bool PlatformBridge::dogHotspotConnected() const
{
    return m_wifiConnected && m_wifiSsid == QStringLiteral("XG03-64T041");
}

void PlatformBridge::deliverWifiSignal(const QString &ssid, int rssi, int percent,
                                       bool connected, double downloadKbps)
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance, [ssid, rssi, percent, connected, downloadKbps] {
        if (s_instance)
            s_instance->applyWifiSignal(ssid, rssi, percent, connected, downloadKbps);
    }, Qt::QueuedConnection);
}

void PlatformBridge::deliverGamepadState(double leftX, double leftY, double rightX,
                                         double rightY, bool connected)
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance,
                              [leftX, leftY, rightX, rightY, connected] {
        if (s_instance)
            s_instance->applyGamepadState(leftX, leftY, rightX, rightY, connected);
                              }, Qt::QueuedConnection);
}

void PlatformBridge::deliverNavigationStep(int direction)
{
    if (!s_instance || direction == 0)
        return;
    const int normalizedDirection = direction < 0 ? -1 : 1;
    QMetaObject::invokeMethod(s_instance, [normalizedDirection] {
        if (s_instance)
            emit s_instance->navigationStepRequested(normalizedDirection);
    }, Qt::QueuedConnection);
}

void PlatformBridge::deliverNavigationDrawerStep(int direction)
{
    if (!s_instance || direction == 0)
        return;
    const int normalizedDirection = direction < 0 ? -1 : 1;
    QMetaObject::invokeMethod(s_instance, [normalizedDirection] {
        if (s_instance)
            emit s_instance->navigationDrawerStepRequested(normalizedDirection);
    }, Qt::QueuedConnection);
}

void PlatformBridge::deliverValveToggleRequest()
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance, [] {
        if (s_instance)
            emit s_instance->valveToggleRequested();
    }, Qt::QueuedConnection);
}

void PlatformBridge::applyWifiSignal(const QString &ssid, int rssi, int percent,
                                     bool connected, double downloadKbps)
{
    percent = std::clamp(percent, 0, 100);
    const QString normalizedSsid = connected ? ssid.trimmed() : QString();
    if (m_wifiSsid == normalizedSsid && m_wifiRssi == rssi
        && m_wifiSignalPercent == percent
        && qFuzzyCompare(m_wifiDownloadKbps + 1.0, downloadKbps + 1.0)
        && m_wifiConnected == connected) {
        return;
    }
    m_wifiSsid = normalizedSsid;
    m_wifiRssi = rssi;
    m_wifiSignalPercent = percent;
    m_wifiDownloadKbps = std::max(0.0, downloadKbps);
    m_wifiConnected = connected;
    emit wifiChanged();
}

void PlatformBridge::applyGamepadState(double leftX, double leftY, double rightX,
                                       double rightY, bool connected)
{
    leftX = std::clamp(leftX, -1.0, 1.0);
    leftY = std::clamp(leftY, -1.0, 1.0);
    rightX = std::clamp(rightX, -1.0, 1.0);
    rightY = std::clamp(rightY, -1.0, 1.0);
    if (!connected)
        leftX = leftY = rightX = rightY = 0.0;

    if (connected)
        m_gamepadWatchdog.start();
    else
        m_gamepadWatchdog.stop();

    const bool changed = m_gamepadConnected != connected
        || !qFuzzyCompare(m_leftStickX + 1.0, leftX + 1.0)
        || !qFuzzyCompare(m_leftStickY + 1.0, leftY + 1.0)
        || !qFuzzyCompare(m_rightStickX + 1.0, rightX + 1.0)
        || !qFuzzyCompare(m_rightStickY + 1.0, rightY + 1.0);
    if (!changed)
        return;

    m_gamepadConnected = connected;
    m_leftStickX = leftX;
    m_leftStickY = leftY;
    m_rightStickX = rightX;
    m_rightStickY = rightY;
    emit gamepadChanged();
}

#ifdef Q_OS_ANDROID
extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeWifiSignal(
    JNIEnv *environment, jclass, jstring ssid, jint rssi, jint percent,
    jboolean connected, jdouble downloadKbps)
{
    QString wifiSsid;
    if (ssid) {
        const jchar *characters = environment->GetStringChars(ssid, nullptr);
        if (characters) {
            wifiSsid = QString::fromUtf16(
                reinterpret_cast<const char16_t *>(characters),
                environment->GetStringLength(ssid));
            environment->ReleaseStringChars(ssid, characters);
        }
    }
    PlatformBridge::deliverWifiSignal(wifiSsid, rssi, percent,
                                      connected == JNI_TRUE, downloadKbps);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeGamepadState(
    JNIEnv *, jclass, jfloat leftX, jfloat leftY, jfloat rightX, jfloat rightY,
    jboolean connected)
{
    PlatformBridge::deliverGamepadState(leftX, leftY, rightX, rightY,
                                        connected == JNI_TRUE);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeNavigationStep(
    JNIEnv *, jclass, jint direction)
{
    PlatformBridge::deliverNavigationStep(direction);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeNavigationDrawerStep(
    JNIEnv *, jclass, jint direction)
{
    PlatformBridge::deliverNavigationDrawerStep(direction);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeValveToggleRequested(
    JNIEnv *, jclass)
{
    PlatformBridge::deliverValveToggleRequest();
}
#endif
