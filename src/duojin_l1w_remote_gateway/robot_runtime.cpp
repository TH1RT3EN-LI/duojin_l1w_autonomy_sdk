#include "robot_runtime.h"

#include <zsl-1w/highlevel.h>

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
    auto nextAction = nextMotion;

    while (m_running.load()) {
        if (!m_sdkDesired.load() && m_robot)
            releaseSdk();
        else if (m_sdkDesired.load() && !m_robot)
            initializeSdk();

        const auto now = CommandArbiter::Clock::now();
        if (now >= nextAction) {
            if (auto action = m_arbiter.takeAction()) {
                const bool dispatched = processAction(*action);
                if (action->action == RobotAction::SoftEstop) {
                    m_arbiter.completeStop(dispatched);
                    if (!dispatched)
                        nextAction = now + std::chrono::milliseconds(50);
                } else {
                    {
                        std::lock_guard lock(m_telemetryMutex);
                        m_telemetry.actionResultSession = action->session;
                        m_telemetry.actionResultSequence = action->sequence;
                        m_telemetry.actionResultAccepted = dispatched;
                        ++m_telemetry.sequence;
                    }
                    m_arbiter.completeAction();
                }
            }
        }

        if (now >= nextMotion) {
            publishMotion(m_arbiter.currentMotion(now));
            nextMotion = now + std::chrono::milliseconds(50);
        }

        if (now >= nextTelemetry) {
            pollTelemetry();
            nextTelemetry = now + std::chrono::milliseconds(100);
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
            if (m_robot->passive() == 0)
                m_lieDownActive = false;
            else
                setError("sdk_release_stop_unconfirmed");
        } catch (...) {
            setError("sdk_release_stop_unconfirmed");
        }
    }
    m_robot.reset();
    m_sdkConnected = false;
    m_mode = MotionMode::Normal;
    m_manualCrawlSession = 0;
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

bool RobotRuntime::processAction(const ActionTarget &action)
{
    if (action.action == RobotAction::ClearEstop) {
        // Unlock is software-only. Startup and STOP both leave the robot in
        // passive mode; only an explicit Stand action may leave passive mode.
        m_stopBursts = 0;
        setActionStatus("estop_cleared");
        return true;
    }
    try {
        stopActiveMotion();
        if (action.action != RobotAction::SoftEstop && m_stopBursts > 0) {
            setError("action_wait_for_stop");
            return false;
        }
        if (m_sdkConnected) {
            try {
                leaveMotionMode();
            } catch (...) {
                // An auxiliary mode-exit failure must not prevent the SDK's
                // emergency passive command from being attempted immediately.
                if (action.action != RobotAction::SoftEstop)
                    throw;
            }
        }
        m_manualCrawlSession = 0;
        // A discrete posture/passive action owns the state transition from here.
        // Do not let deferred neutral frames run after entering passive mode.
        m_stopBursts = 0;

        if (action.action == RobotAction::StandUp) {
            // The SDK owns control while it is active; the vendor runtime
            // rejects commands sent through the separate controller channel.
            if (!m_robot || !m_sdkConnected) {
                setError("sdk_not_connected");
                return false;
            }
            const std::uint32_t result = m_robot->standUp();
            if (result == 0) {
                m_lieDownActive = 0;
                setActionStatus("stand_up_accepted");
            } else
                setError("sdk_action_error_" + std::to_string(result));
            return result == 0;
        }

        if (action.action == RobotAction::CrawlPosture) {
            if (!m_robot || !m_sdkConnected) {
                setError("sdk_not_connected");
                return false;
            }
            const std::uint32_t result = m_robot->crawl(0.0F, 0.0F, 0.0F);
            if (result == 0) {
                m_mode = MotionMode::Crawl;
                m_manualCrawlSession = action.session;
                m_lieDownActive = 0;
                setActionStatus("crawl_accepted");
            } else {
                setError("sdk_action_error_" + std::to_string(result));
            }
            return result == 0;
        }
        if (action.action == RobotAction::LieDown || action.action == RobotAction::SoftEstop) {
            if (!m_robot || !m_sdkConnected) {
                setError("sdk_not_connected");
                return false;
            }
            const std::uint32_t result = action.action == RobotAction::LieDown
                ? m_robot->lieDown() : m_robot->passive();
            if (result == 0) {
                if (action.action == RobotAction::SoftEstop)
                    m_mode = MotionMode::Normal;
                m_lieDownActive = action.action == RobotAction::LieDown;
                setActionStatus(action.action == RobotAction::LieDown
                                    ? "lie_down_accepted" : "soft_estop_accepted");
            } else
                setError("sdk_action_error_" + std::to_string(result));
            return result == 0;
        }
        setError("unknown_action");
        return false;
    } catch (const std::exception &exception) {
        setError(exception.what());
    } catch (...) {
        setError("sdk_action_failed");
    }
    return false;
}

void RobotRuntime::publishMotion(const std::optional<MotionTarget> &target)
{
    if (!m_robot || !m_sdkConnected)
        return;

    if (!target) {
        stopActiveMotion();
        if ((m_manualCrawlSession == 0 || m_arbiter.activeSession() != m_manualCrawlSession)
            && m_mode != MotionMode::Normal && !m_wasMoving && m_stopBursts == 0) {
            try {
                leaveMotionMode();
                m_manualCrawlSession = 0;
                {
                    std::lock_guard lock(m_telemetryMutex);
                    if (m_telemetry.error == "sdk_mode_exit_failed") {
                        m_telemetry.error.clear();
                        if (m_telemetry.actionStatus == "failed")
                            m_telemetry.actionStatus.clear();
                        ++m_telemetry.sequence;
                    }
                }
            } catch (...) {
                setError("sdk_mode_exit_failed");
            }
        }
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
    if (m_lieDownActive) {
        stopActiveMotion();
        setError("lie_down_requires_stand");
        return;
    }

    try {
        if (m_manualCrawlSession != 0 && target->session != m_manualCrawlSession)
            m_manualCrawlSession = 0;
        const MotionMode mode = m_manualCrawlSession == target->session
                && target->mode == MotionMode::Normal ? MotionMode::Crawl : target->mode;
        if (mode != m_mode) {
            stopActiveMotion();
            if (m_stopBursts > 0)
                return;
            leaveMotionMode();
            m_mode = mode;
        }
        // The SDK documents a dead band for each velocity component. Keep
        // small stick noise at zero rather than sending unsupported values.
        const auto deadband = [](float value, float minimum) {
            return std::abs(value) < minimum ? 0.0F : value;
        };
        const float forward = deadband(target->forward, m_mode == MotionMode::Crawl ? 0.1F : 0.05F);
        const float lateral = deadband(target->lateral, 0.1F);
        const float yaw = deadband(target->yawRate, 0.1F);
        if (forward == 0.0F && lateral == 0.0F && yaw == 0.0F) {
            stopActiveMotion();
            return;
        }
        std::uint32_t result = 0;
        if (m_mode == MotionMode::Crawl)
            result = m_robot->crawl(std::clamp(forward, -3.0F, 3.0F),
                                    std::clamp(lateral, -0.5F, 0.5F),
                                    std::clamp(yaw, -1.0F, 1.0F));
        else if (m_mode == MotionMode::Climb)
            result = m_robot->climb(forward, lateral, yaw);
        else
            result = m_robot->move(forward, lateral, yaw);

        // Once any motion frame has been accepted, keep the obligation to send
        // a bounded neutral burst. A later transient SDK error must not erase
        // that obligation and leave the previous velocity running.
        if (result == 0) {
            m_wasMoving = true;
            m_stopBursts = 0;
            clearMotionError();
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
        const bool wasConnected = m_sdkConnected;
        m_sdkConnected = m_robot->checkConnect();
        if (wasConnected != m_sdkConnected) {
            // Neither commands sent just before nor during a link outage may
            // resume automatically when SDK telemetry comes back.
            m_arbiter.invalidateMotion();
            if (!m_sdkConnected)
                m_manualCrawlSession = 0;
        }
        std::lock_guard lock(m_telemetryMutex);
        m_telemetry.sdkConnected = m_sdkConnected;
        if (m_sdkConnected && m_telemetry.actionStatus == "sdk_initializing")
            m_telemetry.actionStatus.clear();
        m_telemetry.estopped = m_arbiter.estopped();
        m_telemetry.commandAgeMs = m_arbiter.commandAgeMs(CommandArbiter::Clock::now());
        m_telemetry.motionMode = m_mode == MotionMode::Crawl ? "crawl"
            : m_mode == MotionMode::Climb ? "climb" : "normal";
        m_telemetry.crawlSession = m_sdkConnected && m_mode == MotionMode::Crawl
            ? m_manualCrawlSession : 0;
        m_telemetry.lieDownActive = m_sdkConnected && m_lieDownActive;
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
        m_arbiter.invalidateMotion();
        m_manualCrawlSession = 0;
        {
            std::lock_guard lock(m_telemetryMutex);
            m_telemetry.sdkConnected = false;
        }
        setError(exception.what());
    } catch (...) {
        m_sdkConnected = false;
        m_arbiter.invalidateMotion();
        m_manualCrawlSession = 0;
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
    try {
        std::uint32_t result = 0;
        if (m_mode == MotionMode::Crawl)
            result = m_robot->crawl(0.0F, 0.0F, 0.0F);
        else if (m_mode == MotionMode::Climb)
            result = m_robot->climb(0.0F, 0.0F, 0.0F);
        else
            result = m_robot->move(0.0F, 0.0F, 0.0F);
        if (result == 0)
            --m_stopBursts;
        else
            setError("sdk_stop_error_" + std::to_string(result));
    } catch (...) {
        setError("sdk_stop_failed");
    }
}

void RobotRuntime::leaveMotionMode()
{
    if (!m_robot)
        return;
    if (m_mode == MotionMode::Crawl)
        m_robot->cancelCrawl();
    else if (m_mode == MotionMode::Climb)
        m_robot->cancelClimb();
    m_mode = MotionMode::Normal;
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

void RobotRuntime::clearMotionError()
{
    std::lock_guard lock(m_telemetryMutex);
    if (m_telemetry.error.rfind("sdk_motion_error_", 0) == 0
        || m_telemetry.error == "sdk_motion_failed") {
        m_telemetry.error.clear();
        if (m_telemetry.actionStatus == "failed")
            m_telemetry.actionStatus.clear();
        ++m_telemetry.sequence;
    }
}

} // namespace duojin::remote
