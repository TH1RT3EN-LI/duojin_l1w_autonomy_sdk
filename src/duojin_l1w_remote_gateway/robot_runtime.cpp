#include "robot_runtime.h"

#include <zsl-1w/highlevel.h>

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <exception>
#include <thread>
#include <utility>
#include <vector>

namespace duojin::remote {
namespace {

float vectorValue(const std::vector<float> &values, std::size_t index)
{
    return index < values.size() ? values[index] : 0.0F;
}

std::array<float, 16> jointValues(const std::vector<float> &abad,
                                  const std::vector<float> &hip,
                                  const std::vector<float> &knee,
                                  const std::vector<float> &foot)
{
    std::array<float, 16> values{};
    for (std::size_t leg = 0; leg < 4; ++leg) {
        values[leg * 4] = vectorValue(abad, leg);
        values[leg * 4 + 1] = vectorValue(hip, leg);
        values[leg * 4 + 2] = vectorValue(knee, leg);
        values[leg * 4 + 3] = vectorValue(foot, leg);
    }
    return values;
}

} // namespace

RobotRuntime::RobotRuntime(CommandArbiter &arbiter, GatewayConfig config)
    : m_arbiter(arbiter), m_config(std::move(config))
{
}

RobotRuntime::~RobotRuntime()
{
    stop();
}

void RobotRuntime::start()
{
    bool expected = false;
    if (!m_running.compare_exchange_strong(expected, true))
        return;
    {
        std::lock_guard lock(m_sdkStateMutex);
        m_sdkTransition = true;
    }
    m_thread = std::thread(&RobotRuntime::run, this);
}

void RobotRuntime::stop()
{
    if (!m_running.exchange(false))
        return;
    if (m_thread.joinable())
        m_thread.join();
}

bool RobotRuntime::setSdkEnabled(bool enabled)
{
    if (!enabled)
        m_arbiter.forceEstop();
    m_sdkDesired.store(enabled);
    std::unique_lock lock(m_sdkStateMutex);
    return m_sdkStateChanged.wait_for(lock, std::chrono::seconds(3), [this, enabled] {
        return m_sdkActive == enabled && !m_sdkTransition;
    });
}

TelemetrySnapshot RobotRuntime::telemetry() const
{
    std::lock_guard lock(m_telemetryMutex);
    return m_telemetry;
}

void RobotRuntime::run()
{
    initializeSdk();
    auto nextMotion = CommandArbiter::Clock::now();
    auto nextTelemetry = nextMotion;
    auto nextControllerHeartbeat = nextMotion;

    while (m_running.load()) {
        if (!m_sdkDesired.load() && m_robot)
            releaseSdk();
        else if (m_sdkDesired.load() && !m_robot)
            initializeSdk();

        const auto now = CommandArbiter::Clock::now();
        if (auto action = m_arbiter.takeAction())
            processAction(*action);

        if (now >= nextMotion) {
            publishMotion(m_arbiter.currentMotion(now));
            nextMotion = now + std::chrono::milliseconds(50);
        }

        if (now >= nextTelemetry) {
            pollTelemetry();
            nextTelemetry = now + std::chrono::milliseconds(100);
        }
        if (m_robot && now >= nextControllerHeartbeat) {
            sendControllerHeartbeat();
            nextControllerHeartbeat = now + std::chrono::milliseconds(50);
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(4));
    }

    releaseSdk();
}

void RobotRuntime::initializeSdk()
{
    {
        std::lock_guard lock(m_sdkStateMutex);
        m_sdkTransition = true;
    }
    try {
        m_robot = std::make_unique<mc_sdk::zsl_1w::HighLevel>();
        m_robot->initRobot(m_config.localIp, m_config.localPort, m_config.robotIp);
        {
            std::lock_guard lock(m_sdkStateMutex);
            m_sdkActive = true;
            m_sdkTransition = false;
        }
        m_sdkStateChanged.notify_all();
        setActionStatus("sdk_initializing");
    } catch (const std::exception &exception) {
        m_robot.reset();
        {
            std::lock_guard lock(m_sdkStateMutex);
            m_sdkActive = false;
            m_sdkTransition = false;
        }
        m_sdkStateChanged.notify_all();
        setError(exception.what());
    } catch (...) {
        m_robot.reset();
        {
            std::lock_guard lock(m_sdkStateMutex);
            m_sdkActive = false;
            m_sdkTransition = false;
        }
        m_sdkStateChanged.notify_all();
        setError("sdk_initialization_failed");
    }
}

void RobotRuntime::releaseSdk()
{
    {
        std::lock_guard lock(m_sdkStateMutex);
        m_sdkTransition = true;
    }
    if (m_robot) {
        try {
            m_robot->passive();
        } catch (...) {
            setError("sdk_release_stop_unconfirmed");
        }
    }
    m_robot.reset();
    closeControllerSession();
    m_sdkConnected = false;
    m_wasMoving = false;
    m_stopBursts = 0;
    {
        std::lock_guard lock(m_telemetryMutex);
        m_telemetry.sdkConnected = false;
    }
    {
        std::lock_guard lock(m_sdkStateMutex);
        m_sdkActive = false;
        m_sdkTransition = false;
    }
    m_sdkStateChanged.notify_all();
}

void RobotRuntime::processAction(const ActionTarget &action)
{
    if (action.action == RobotAction::ClearEstop) {
        // Unlock is software-only. Startup and STOP both leave the robot in
        // passive mode; only an explicit Stand action may leave passive mode.
        m_stopBursts = 0;
        setActionStatus("estop_cleared");
        return;
    }
    try {
        stopActiveMotion();
        // A discrete posture/passive action owns the state transition from here.
        // Do not let deferred neutral frames run after entering passive mode.
        m_stopBursts = 0;

        bool submitted = false;
        if (action.action == RobotAction::StandUp) {
            // Dog Controller 2.5.1: DogAttitudeCommandValue.STAND (122).
            submitted = sendOfficialControllerCommand(122);
        } else if (action.action == RobotAction::CrawlPosture) {
            // Dog Controller 2.5.1: DogAttitudeCommandValue.DOWN (106).
            submitted = sendOfficialControllerCommand(106);
        } else if (action.action == RobotAction::Lock) {
            // Dog Controller 2.5.1: DogSportModeCommandValue.LOCK (155).
            submitted = sendOfficialControllerCommand(155);
        } else if (action.action == RobotAction::StayMode) {
            // Dog Controller 2.5.1: DogSportModeCommandValue.STAY (154).
            submitted = sendOfficialControllerCommand(154);
        } else {
            if (!m_robot || !m_sdkConnected) {
                setError("sdk_not_connected");
                return;
            }
            const std::uint32_t result = m_robot->passive();
            if (result == 0)
                setActionStatus("soft_estop_accepted");
            else
                setError("sdk_action_error_" + std::to_string(result));
            return;
        }

        if (submitted) {
            if (action.action == RobotAction::StandUp)
                setActionStatus("stand_up_sent_unverified");
            else if (action.action == RobotAction::CrawlPosture)
                setActionStatus("crawl_sent_unverified");
            else if (action.action == RobotAction::Lock)
                setActionStatus("lock_sent_unverified");
            else if (action.action == RobotAction::StayMode)
                setActionStatus("stay_mode_sent_unverified");
        } else {
            setError("official_controller_command_failed");
        }
    } catch (const std::exception &exception) {
        setError(exception.what());
    } catch (...) {
        setError("sdk_action_failed");
    }
}

bool RobotRuntime::ensureControllerSession()
{
    if (m_controllerSocket >= 0)
        return true;

    const int socketFd = ::socket(AF_INET, SOCK_DGRAM, 0);
    if (socketFd < 0)
        return false;

    sockaddr_in destination{};
    destination.sin_family = AF_INET;
    destination.sin_port = htons(8081);
    if (::inet_pton(AF_INET, m_config.robotIp.c_str(), &destination.sin_addr) != 1) {
        ::close(socketFd);
        return false;
    }

    if (::connect(socketFd, reinterpret_cast<const sockaddr *>(&destination),
                  sizeof(destination)) != 0) {
        ::close(socketFd);
        return false;
    }
    m_controllerSocket = socketFd;
    return true;
}

void RobotRuntime::closeControllerSession()
{
    if (m_controllerSocket < 0)
        return;
    ::close(m_controllerSocket);
    m_controllerSocket = -1;
}

bool RobotRuntime::sendControllerPayload(const std::string &payload)
{
    if (!ensureControllerSession())
        return false;
    const auto sent = ::send(m_controllerSocket, payload.data(), payload.size(), 0);
    if (sent == static_cast<ssize_t>(payload.size()))
        return true;
    closeControllerSession();
    return false;
}

void RobotRuntime::sendControllerHeartbeat()
{
    // Dog Controller 2.5.1 keeps one UDP source port alive with a 50 ms
    // heartbeat. Sport-mode commands are accepted in that same session.
    sendControllerPayload("{\"type\":\"heartbeat\"}");
}

bool RobotRuntime::sendOfficialControllerCommand(int command)
{
    // The vendor handheld sends five identical action datagrams through its
    // persistent heartbeat socket. Keep ordering on the SDK owner thread.
    if (!sendControllerPayload("{\"type\":\"heartbeat\"}"))
        return false;
    const std::string payload = "{\"cmd\":" + std::to_string(command)
        + ",\"type\":\"cmd\"}";

    bool sentAll = true;
    for (int repeat = 0; repeat < 5; ++repeat)
        sentAll = sendControllerPayload(payload) && sentAll;
    return sentAll;
}

void RobotRuntime::publishMotion(const std::optional<MotionTarget> &target)
{
    if (!m_robot || !m_sdkConnected)
        return;

    if (!target) {
        stopActiveMotion();
        return;
    }

    const bool requestsMovement = std::abs(target->forward)
                                      + std::abs(target->lateral)
                                      + std::abs(target->yawRate)
                                  > 0.001F;
    if (!requestsMovement) {
        stopActiveMotion();
        return;
    }

    try {
        const std::uint32_t result = m_robot->move(
            target->forward, target->lateral, target->yawRate);

        // Once any motion frame has been accepted, keep the obligation to send
        // a bounded neutral burst. A later transient SDK error must not erase
        // that obligation and leave the previous velocity running.
        if (result == 0) {
            m_wasMoving = true;
            m_stopBursts = 0;
        }
        if (result != 0)
            setError("sdk_motion_error_" + std::to_string(result));
    } catch (...) {
        setError("sdk_motion_failed");
    }
}

void RobotRuntime::pollTelemetry()
{
    if (!m_robot)
        return;

    try {
        m_sdkConnected = m_robot->checkConnect();
        std::lock_guard lock(m_telemetryMutex);
        m_telemetry.sdkConnected = m_sdkConnected;
        m_telemetry.estopped = m_arbiter.estopped();
        m_telemetry.commandAgeMs = m_arbiter.commandAgeMs(CommandArbiter::Clock::now());
        m_telemetry.motionMode = "normal";
        ++m_telemetry.sequence;
        if (!m_sdkConnected)
            return;

        const auto rpy = m_robot->getRPY();
        const auto velocity = m_robot->getBodyVelocity();
        m_telemetry.battery = std::clamp(static_cast<int>(m_robot->getBatteryPower()), 0, 100);
        m_telemetry.controlMode = static_cast<int>(m_robot->getCurrentCtrlmode());
        m_telemetry.roll = vectorValue(rpy, 0);
        m_telemetry.pitch = vectorValue(rpy, 1);
        m_telemetry.yaw = vectorValue(rpy, 2);
        m_telemetry.velocityX = vectorValue(velocity, 0);
        m_telemetry.velocityY = vectorValue(velocity, 1);
        m_telemetry.velocityYaw = vectorValue(velocity, 2);
        m_telemetry.joints = jointValues(m_robot->getLegAbadJoint(),
                                         m_robot->getLegHipJoint(),
                                         m_robot->getLegKneeJoint(),
                                         m_robot->getLegFootJoint());
    } catch (const std::exception &exception) {
        m_sdkConnected = false;
        {
            std::lock_guard lock(m_telemetryMutex);
            m_telemetry.sdkConnected = false;
        }
        setError(exception.what());
    } catch (...) {
        m_sdkConnected = false;
        {
            std::lock_guard lock(m_telemetryMutex);
            m_telemetry.sdkConnected = false;
        }
        setError("sdk_telemetry_failed");
    }
}

void RobotRuntime::stopActiveMotion()
{
    if (!m_robot || !m_sdkConnected)
        return;
    if (m_wasMoving) {
        m_wasMoving = false;
        m_stopBursts = 3;
    }
    if (m_stopBursts <= 0)
        return;
    m_robot->move(0.0F, 0.0F, 0.0F);
    --m_stopBursts;
}

void RobotRuntime::setError(std::string error)
{
    std::lock_guard lock(m_telemetryMutex);
    m_telemetry.error = std::move(error);
    m_telemetry.actionStatus = "failed";
    ++m_telemetry.sequence;
}

void RobotRuntime::setActionStatus(std::string status)
{
    std::lock_guard lock(m_telemetryMutex);
    m_telemetry.actionStatus = std::move(status);
    m_telemetry.error.clear();
    ++m_telemetry.sequence;
}

} // namespace duojin::remote
