#include "platformbridge.h"

#include <QMetaObject>
#include <QtGlobal>

#include <algorithm>

#ifdef Q_OS_ANDROID
#include <QJniObject>
#include <jni.h>
#endif

PlatformBridge *PlatformBridge::s_instance = nullptr;

PlatformBridge::PlatformBridge(QObject *parent)
    : QObject(parent)
{
    s_instance = this;
}

PlatformBridge::~PlatformBridge()
{
    if (s_instance == this)
        s_instance = nullptr;
}

void PlatformBridge::configureDogHotspot()
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/GameActivity", "configureDogHotspot", "()V");
#endif
}

void PlatformBridge::setGamepadInputLocked(bool locked)
{
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/GameActivity",
                                      "setControllerInputLocked", "(Z)V",
                                      jboolean(locked));
#else
    Q_UNUSED(locked)
#endif
}

void PlatformBridge::invalidateGamepadSamples()
{
    m_gamepadSampleEpoch.fetch_add(1, std::memory_order_relaxed);
}

void PlatformBridge::setJogShoulder(bool enabled, bool left)
{
    ++m_jogGeneration;
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/GameActivity", "setJogShoulder", "(ZZJ)V",
                                      jboolean(enabled), jboolean(left), jlong(m_jogGeneration));
#else
    Q_UNUSED(enabled)
    Q_UNUSED(left)
#endif
}

void PlatformBridge::deliverJogShoulder(bool down, qint64 generation)
{
    if (!s_instance) return;
    QMetaObject::invokeMethod(s_instance, [down, generation] {
        if (s_instance && generation == s_instance->m_jogGeneration)
            emit s_instance->jogShoulderChanged(down);
    }, Qt::QueuedConnection);
}

void PlatformBridge::setArmChords(int binding)
{
    if (m_armChords == binding) return;
    m_armChords = binding;
    ++m_armChordGeneration;
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/GameActivity", "setArmChords",
                                      "(IJ)V", jint(binding), jlong(m_armChordGeneration));
#endif
    emit armChordsChanged();
}

void PlatformBridge::deliverArmChord(bool stop, qint64 generation)
{
    if (!s_instance) return;
    QMetaObject::invokeMethod(s_instance, [stop, generation] {
        if (s_instance && generation == s_instance->m_armChordGeneration && s_instance->m_armChords)
            emit s_instance->armChordRequested(stop);
    }, Qt::QueuedConnection);
}

void PlatformBridge::setShoulderAShortcut(const QString &binding)
{
    if (binding == m_shoulderAShortcut)
        return;
    m_shoulderAShortcut = binding;
    ++m_shoulderAShortcutGeneration;
#ifdef Q_OS_ANDROID
    QJniObject::callStaticMethod<void>("com/duojin/l1wremote/GameActivity", "setShoulderAShortcut",
                                      "(Ljava/lang/String;J)V", QJniObject::fromString(binding == QStringLiteral("stand") ? QStringLiteral("R1") : binding).object<jstring>(),
                                      jlong(m_shoulderAShortcutGeneration));
#endif
    emit shoulderAShortcutChanged();
}

void PlatformBridge::deliverShoulderA(qint64 generation)
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance, [generation] {
        if (s_instance && generation == s_instance->m_shoulderAShortcutGeneration
                && !s_instance->m_shoulderAShortcut.isEmpty())
            emit s_instance->shoulderARequested();
    }, Qt::QueuedConnection);
}

bool PlatformBridge::dogHotspotConnected() const
{
    return m_wifiConnected && !m_targetSsid.isEmpty() && m_wifiSsid == m_targetSsid;
}

void PlatformBridge::deliverWifiSignal(const QString &ssid, int rssi, int percent,
                                       bool connected, double downloadKbps, const QString &hotspotStatus,
                                       const QString &targetSsid)
{
    if (!s_instance)
        return;
    QMetaObject::invokeMethod(s_instance, [ssid, rssi, percent, connected, downloadKbps, hotspotStatus, targetSsid] {
        if (s_instance)
            s_instance->applyWifiSignal(ssid, rssi, percent, connected, downloadKbps, hotspotStatus, targetSsid);
    }, Qt::QueuedConnection);
}

void PlatformBridge::deliverGamepadState(double leftX, double leftY, double rightX,
                                         double rightY, bool connected, bool realSample)
{
    if (!s_instance)
        return;
    const quint64 epoch = s_instance->m_gamepadSampleEpoch.load(std::memory_order_relaxed);
    QMetaObject::invokeMethod(s_instance,
                              [leftX, leftY, rightX, rightY, connected, realSample, epoch] {
        if (s_instance)
            s_instance->applyGamepadState(leftX, leftY, rightX, rightY, connected, realSample, epoch);
                              }, Qt::QueuedConnection);
}

void PlatformBridge::deliverNavigationStep(int direction)
{
    if (!s_instance || direction == 0)
        return;
    const int normalizedDirection = direction < 0 ? -1 : 1;
    const quint64 epoch = s_instance->m_gamepadSampleEpoch.load(std::memory_order_relaxed);
    QMetaObject::invokeMethod(s_instance, [normalizedDirection, epoch] {
        if (s_instance && epoch == s_instance->m_gamepadSampleEpoch.load(std::memory_order_relaxed))
            emit s_instance->navigationStepRequested(normalizedDirection);
    }, Qt::QueuedConnection);
}

void PlatformBridge::deliverNavigationDrawerStep(int direction)
{
    if (!s_instance || direction == 0)
        return;
    const int normalizedDirection = direction < 0 ? -1 : 1;
    const quint64 epoch = s_instance->m_gamepadSampleEpoch.load(std::memory_order_relaxed);
    QMetaObject::invokeMethod(s_instance, [normalizedDirection, epoch] {
        if (s_instance && epoch == s_instance->m_gamepadSampleEpoch.load(std::memory_order_relaxed))
            emit s_instance->navigationDrawerStepRequested(normalizedDirection);
    }, Qt::QueuedConnection);
}

void PlatformBridge::applyWifiSignal(const QString &ssid, int rssi, int percent,
                                     bool connected, double downloadKbps, const QString &hotspotStatus,
                                     const QString &targetSsid)
{
    percent = std::clamp(percent, 0, 100);
    const QString normalizedSsid = connected ? ssid : QString();
    if (m_wifiSsid == normalizedSsid && m_wifiRssi == rssi
        && m_wifiSignalPercent == percent
        && qFuzzyCompare(m_wifiDownloadKbps + 1.0, downloadKbps + 1.0)
        && m_wifiConnected == connected && m_hotspotStatus == hotspotStatus && m_targetSsid == targetSsid) {
        return;
    }
    m_wifiSsid = normalizedSsid;
    m_hotspotStatus = hotspotStatus;
    m_targetSsid = targetSsid;
    m_wifiRssi = rssi;
    m_wifiSignalPercent = percent;
    m_wifiDownloadKbps = std::max(0.0, downloadKbps);
    m_wifiConnected = connected;
    emit wifiChanged();
}

void PlatformBridge::applyGamepadState(double leftX, double leftY, double rightX,
                                       double rightY, bool connected, bool realSample, quint64 epoch)
{
    realSample = realSample && connected;
    if (realSample && epoch != m_gamepadSampleEpoch.load(std::memory_order_relaxed)) {
        // A discarded sample may have changed the physical stick position.
        // Invalidate any neutral evidence before processing newer samples.
        emit gamepadInputInvalidated();
        return;
    }
    if (!realSample)
        emit gamepadInputInvalidated();
    leftX = std::clamp(leftX, -1.0, 1.0);
    leftY = std::clamp(leftY, -1.0, 1.0);
    rightX = std::clamp(rightX, -1.0, 1.0);
    rightY = std::clamp(rightY, -1.0, 1.0);
    if (!realSample)
        leftX = leftY = rightX = rightY = 0.0;

    // Android reports axis changes, not a periodic input heartbeat. A held
    // value remains valid until release, focus loss or device invalidation.

    const bool changed = m_gamepadConnected != connected
        || !qFuzzyCompare(m_leftStickX + 1.0, leftX + 1.0)
        || !qFuzzyCompare(m_leftStickY + 1.0, leftY + 1.0)
        || !qFuzzyCompare(m_rightStickX + 1.0, rightX + 1.0)
        || !qFuzzyCompare(m_rightStickY + 1.0, rightY + 1.0);
    if (changed) {
        m_gamepadConnected = connected;
        m_leftStickX = leftX;
        m_leftStickY = leftY;
        m_rightStickX = rightX;
        m_rightStickY = rightY;
        emit gamepadChanged();
    }
    if (realSample && epoch == m_gamepadSampleEpoch.load(std::memory_order_relaxed))
        emit gamepadSample();
}

#ifdef Q_OS_ANDROID
extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeJogShoulder(JNIEnv *, jclass, jboolean down, jlong generation)
{
    PlatformBridge::deliverJogShoulder(down == JNI_TRUE, generation);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeArmChord(JNIEnv *, jclass, jboolean stop, jlong generation)
{
    PlatformBridge::deliverArmChord(stop == JNI_TRUE, generation);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeShoulderA(JNIEnv *, jclass, jlong generation)
{
    PlatformBridge::deliverShoulderA(generation);
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeWifiSignal(
    JNIEnv *, jclass, jstring ssid, jint rssi, jint percent,
    jboolean connected, jdouble downloadKbps, jstring hotspotStatus, jstring targetSsid)
{
    PlatformBridge::deliverWifiSignal(QJniObject(ssid).toString(), rssi, percent, connected == JNI_TRUE,
                                      downloadKbps, QJniObject(hotspotStatus).toString(),
                                      QJniObject(targetSsid).toString());
}

extern "C" JNIEXPORT void JNICALL
Java_com_duojin_l1wremote_GameActivity_nativeGamepadState(
    JNIEnv *, jclass, jfloat leftX, jfloat leftY, jfloat rightX, jfloat rightY,
    jboolean connected, jboolean realSample)
{
    PlatformBridge::deliverGamepadState(leftX, leftY, rightX, rightY,
                                        connected == JNI_TRUE, realSample == JNI_TRUE);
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

#endif
