#pragma once

#include <QObject>
#include <QString>
#include <atomic>

class PlatformBridge final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool wifiConnected READ wifiConnected NOTIFY wifiChanged)
    Q_PROPERTY(QString hotspotStatus READ hotspotStatus NOTIFY wifiChanged)
    Q_PROPERTY(QString wifiSsid READ wifiSsid NOTIFY wifiChanged)
    Q_PROPERTY(int wifiRssi READ wifiRssi NOTIFY wifiChanged)
    Q_PROPERTY(int wifiSignalPercent READ wifiSignalPercent NOTIFY wifiChanged)
    Q_PROPERTY(double wifiDownloadKbps READ wifiDownloadKbps NOTIFY wifiChanged)
    Q_PROPERTY(bool dogHotspotConnected READ dogHotspotConnected NOTIFY wifiChanged)
    Q_PROPERTY(bool gamepadConnected READ gamepadConnected NOTIFY gamepadChanged)
    Q_PROPERTY(int armChords READ armChords WRITE setArmChords NOTIFY armChordsChanged)
    Q_PROPERTY(QString shoulderAShortcut READ shoulderAShortcut WRITE setShoulderAShortcut NOTIFY shoulderAShortcutChanged)
    Q_PROPERTY(double leftStickX READ leftStickX NOTIFY gamepadChanged)
    Q_PROPERTY(double leftStickY READ leftStickY NOTIFY gamepadChanged)
    Q_PROPERTY(double rightStickX READ rightStickX NOTIFY gamepadChanged)
    Q_PROPERTY(double rightStickY READ rightStickY NOTIFY gamepadChanged)

public:
    explicit PlatformBridge(QObject *parent = nullptr);
    ~PlatformBridge() override;

    bool wifiConnected() const { return m_wifiConnected; }
    QString hotspotStatus() const { return m_hotspotStatus; }
    QString wifiSsid() const { return m_wifiSsid; }
    int wifiRssi() const { return m_wifiRssi; }
    int wifiSignalPercent() const { return m_wifiSignalPercent; }
    double wifiDownloadKbps() const { return m_wifiDownloadKbps; }
    bool dogHotspotConnected() const;
    bool gamepadConnected() const { return m_gamepadConnected; }
    int armChords() const { return m_armChords; }
    void setArmChords(int binding);
    static void deliverArmChord(bool stop, qint64 generation);
    QString shoulderAShortcut() const { return m_shoulderAShortcut; }
    void setShoulderAShortcut(const QString &binding);
    double leftStickX() const { return m_leftStickX; }
    double leftStickY() const { return m_leftStickY; }
    double rightStickX() const { return m_rightStickX; }
    double rightStickY() const { return m_rightStickY; }

    Q_INVOKABLE void configureDogHotspot();
    Q_INVOKABLE void setJogShoulder(bool enabled, bool left);
    static void deliverJogShoulder(bool down, qint64 generation);
    Q_INVOKABLE void setGamepadInputLocked(bool locked);
    Q_INVOKABLE void invalidateGamepadSamples();

    static void deliverWifiSignal(const QString &ssid, int rssi, int percent,
                                  bool connected, double downloadKbps, const QString &hotspotStatus,
                                  const QString &targetSsid);
    static void deliverGamepadState(double leftX, double leftY, double rightX,
                                    double rightY, bool connected, bool realSample);
    static void deliverNavigationStep(int direction);
    static void deliverNavigationDrawerStep(int direction);
    static void deliverShoulderA(qint64 generation);

signals:
    void jogShoulderChanged(bool down);
    void wifiChanged();
    void gamepadChanged();
    void gamepadSample();
    void gamepadInputInvalidated();
    void navigationStepRequested(int direction);
    void navigationDrawerStepRequested(int direction);
    void armChordsChanged();
    void armChordRequested(bool stop);
    void shoulderAShortcutChanged();
    void shoulderARequested();

private:
    void applyWifiSignal(const QString &ssid, int rssi, int percent,
                         bool connected, double downloadKbps, const QString &hotspotStatus,
                         const QString &targetSsid);
    void applyGamepadState(double leftX, double leftY, double rightX,
                           double rightY, bool connected, bool realSample, quint64 epoch);

    static PlatformBridge *s_instance;
    bool m_wifiConnected = false;
    QString m_wifiSsid;
    QString m_hotspotStatus;
    QString m_targetSsid;
    int m_wifiRssi = -127;
    int m_wifiSignalPercent = 0;
    double m_wifiDownloadKbps = 0.0;
    std::atomic<quint64> m_gamepadSampleEpoch{0};
    bool m_gamepadConnected = false;
    int m_armChords = 0;
    qint64 m_armChordGeneration = 0;
    QString m_shoulderAShortcut;
    qint64 m_jogGeneration = 0;
    qint64 m_shoulderAShortcutGeneration = 0;
    double m_leftStickX = 0.0;
    double m_leftStickY = 0.0;
    double m_rightStickX = 0.0;
    double m_rightStickY = 0.0;
};
