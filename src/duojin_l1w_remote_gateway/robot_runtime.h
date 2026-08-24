#pragma once

#include "command_arbiter.h"
#include "gateway_config.h"

#include <atomic>
#include <array>
#include <condition_variable>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>

namespace mc_sdk::zsl_1w {
class HighLevel;
}

namespace duojin::remote {

struct TelemetrySnapshot {
    std::uint64_t sequence = 0;
    bool sdkConnected = false;
    bool estopped = true;
    int battery = -1;
    int controlMode = -1;
    float roll = 0.0F;
    float pitch = 0.0F;
    float yaw = 0.0F;
    float velocityX = 0.0F;
    float velocityY = 0.0F;
    float velocityYaw = 0.0F;
    std::array<float, 16> joints{};
    long commandAgeMs = -1;
    std::string motionMode = "normal";
    std::string actionStatus;
    std::string error;
};

class RobotRuntime final
{
public:
    RobotRuntime(CommandArbiter &arbiter, GatewayConfig config);
    ~RobotRuntime();

    void start();
    void stop();
    bool setSdkEnabled(bool enabled);
    TelemetrySnapshot telemetry() const;

private:
    void run();
    void initializeSdk();
    void releaseSdk();
    void processAction(const ActionTarget &action);
    void publishMotion(const std::optional<MotionTarget> &target);
    void pollTelemetry();
    void stopActiveMotion();
    bool ensureControllerSession();
    void closeControllerSession();
    bool sendControllerPayload(const std::string &payload);
    void sendControllerHeartbeat();
    bool sendOfficialControllerCommand(int command);
    void setError(std::string error);
    void setActionStatus(std::string status);

    CommandArbiter &m_arbiter;
    GatewayConfig m_config;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_sdkDesired{true};
    std::thread m_thread;
    std::unique_ptr<mc_sdk::zsl_1w::HighLevel> m_robot;
    bool m_sdkConnected = false;
    bool m_wasMoving = false;
    int m_stopBursts = 0;
    int m_controllerSocket = -1;
    mutable std::mutex m_sdkStateMutex;
    std::condition_variable m_sdkStateChanged;
    bool m_sdkActive = false;
    bool m_sdkTransition = false;

    mutable std::mutex m_telemetryMutex;
    TelemetrySnapshot m_telemetry;
};

} // namespace duojin::remote
