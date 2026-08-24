#pragma once

#include <QObject>
#include <QString>
#include <QTimer>

class PlatformBridge final : public QObject
{
    Q_OBJECT
    Q_PROPERTY(bool wifiConnected READ wifiConnected NOTIFY wifiChanged)
    Q_PROPERTY(QString wifiSsid READ wifiSsid NOTIFY wifiChanged)
    Q_PROPERTY(int wifiRssi READ wifiRssi NOTIFY wifiChanged)
    Q_PROPERTY(int wifiSignalPercent READ wifiSignalPercent NOTIFY wifiChanged)
    Q_PROPERTY(double wifiDownloadKbps READ wifiDownloadKbps NOTIFY wifiChanged)
    Q_PROPERTY(bool dogHotspotConnected READ dogHotspotConnected NOTIFY wifiChanged)
    Q_PROPERTY(bool gamepadConnected READ gamepadConnected NOTIFY gamepadChanged)
    Q_PROPERTY(double leftStickX READ leftStickX NOTIFY gamepadChanged)
    Q_PROPERTY(double leftStickY READ leftStickY NOTIFY gamepadChanged)
    Q_PROPERTY(double rightStickX READ rightStickX NOTIFY gamepadChanged)
    Q_PROPERTY(double rightStickY READ rightStickY NOTIFY gamepadChanged)

public:
    explicit PlatformBridge(QObject *parent = nullptr);
    ~PlatformBridge() override;

    bool wifiConnected() const { return m_wifiConnected; }
    QString wifiSsid() const { return m_wifiSsid; }
    int wifiRssi() const { return m_wifiRssi; }
    int wifiSignalPercent() const { return m_wifiSignalPercent; }
    double wifiDownloadKbps() const { return m_wifiDownloadKbps; }
    bool dogHotspotConnected() const;
    bool gamepadConnected() const { return m_gamepadConnected; }
    double leftStickX() const { return m_leftStickX; }
    double leftStickY() const { return m_leftStickY; }
    double rightStickX() const { return m_rightStickX; }
    double rightStickY() const { return m_rightStickY; }

    static void deliverWifiSignal(const QString &ssid, int rssi, int percent,
                                  bool connected, double downloadKbps);
    static void deliverGamepadState(double leftX, double leftY, double rightX,
                                    double rightY, bool connected);
    static void deliverNavigationStep(int direction);
    static void deliverNavigationDrawerStep(int direction);
    static void deliverValveToggleRequest();

signals:
    void wifiChanged();
    void gamepadChanged();
    void navigationStepRequested(int direction);
    void navigationDrawerStepRequested(int direction);
    void valveToggleRequested();

private:
    void applyWifiSignal(const QString &ssid, int rssi, int percent,
                         bool connected, double downloadKbps);
    void applyGamepadState(double leftX, double leftY, double rightX,
                           double rightY, bool connected);

    static PlatformBridge *s_instance;
    bool m_wifiConnected = false;
    QString m_wifiSsid;
    int m_wifiRssi = -127;
    int m_wifiSignalPercent = 0;
    double m_wifiDownloadKbps = 0.0;
    QTimer m_gamepadWatchdog;
    bool m_gamepadConnected = false;
    double m_leftStickX = 0.0;
    double m_leftStickY = 0.0;
    double m_rightStickX = 0.0;
    double m_rightStickY = 0.0;
};
