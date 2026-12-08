#pragma once

#include <chrono>
#include <cstdint>
#include <mutex>
#include <optional>
#include <string>

namespace duojin::remote {

enum class MotionMode { Normal, Crawl, Climb };

enum class RobotAction {
    StandUp,
    CrawlPosture,
    LieDown,
    Lock,
    StayMode,
    SoftEstop,
    ClearEstop
};

struct MotionTarget {
    std::uint64_t session = 0;
    std::uint64_t sequence = 0;
    MotionMode mode = MotionMode::Normal;
    float forward = 0.0F;
    float lateral = 0.0F;
    float yawRate = 0.0F;
    std::chrono::steady_clock::time_point receivedAt;
    std::chrono::steady_clock::time_point expiresAt;
};

struct ActionTarget {
    std::uint64_t session = 0;
    std::uint64_t sequence = 0;
    RobotAction action = RobotAction::SoftEstop;
};

class CommandArbiter final
{
public:
    using Clock = std::chrono::steady_clock;
    explicit CommandArbiter(std::string stopStateFile = {});

    bool activateSession(std::uint64_t session);
    void revokeSession(std::uint64_t session);
    void forceEstop();
    void invalidateMotion();

    bool submitMotion(const MotionTarget &candidate, std::string &error);
    bool submitAction(const ActionTarget &candidate, std::string &error);

    std::optional<MotionTarget> currentMotion(Clock::time_point now) const;
    std::optional<ActionTarget> takeAction();
    void completeAction();
    // A STOP remains latched until the SDK owner reports successful dispatch.
    void completeStop(bool dispatched);

    bool estopped() const;
    std::uint64_t activeSession() const;
    long commandAgeMs(Clock::time_point now) const;

private:
    void clearMotionLocked();
    bool persistExplicitStop(bool stopped);

    mutable std::mutex m_mutex;
    std::uint64_t m_activeSession = 0;
    std::uint64_t m_lastSequence = 0;
    std::optional<MotionTarget> m_motion;
    std::optional<ActionTarget> m_action;
    bool m_actionInFlight = false;
    std::optional<ActionTarget> m_stopAction;
    bool m_stopInFlight = false;
    bool m_estopped = true;
    // User or SDK stop survives connection replacement; the initial session
    // itself does not require a separate STOP release.
    bool m_explicitStop = false;
    std::string m_stopStateFile;
};

} // namespace duojin::remote
