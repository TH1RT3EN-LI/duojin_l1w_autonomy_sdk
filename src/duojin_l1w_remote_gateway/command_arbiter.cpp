#include "command_arbiter.h"

#include <cmath>
#include <cerrno>
#include <cstdio>
#include <fcntl.h>
#include <unistd.h>
#include <utility>

namespace duojin::remote {
namespace {

bool finiteAndBounded(const MotionTarget &target)
{
    if (!std::isfinite(target.forward) || !std::isfinite(target.lateral)
        || !std::isfinite(target.yawRate)) {
        return false;
    }

    if (target.mode == MotionMode::Crawl)
        return std::abs(target.forward) <= 3.0F
            && std::abs(target.lateral) <= 0.5F && std::abs(target.yawRate) <= 1.0F;
    if (target.mode == MotionMode::Climb)
        return std::abs(target.forward) <= 1.0F
            && std::abs(target.lateral) <= 0.3F && std::abs(target.yawRate) <= 0.5F;
    if (target.mode != MotionMode::Normal)
        return false;
    return std::abs(target.forward) <= 1.5F
        && std::abs(target.lateral) <= 1.0F
        && std::abs(target.yawRate) <= 1.8F;
}

} // namespace

CommandArbiter::CommandArbiter(std::string stopStateFile)
    : m_stopStateFile(std::move(stopStateFile))
{
    if (!m_stopStateFile.empty()) {
        const int exists = ::access(m_stopStateFile.c_str(), F_OK);
        // An inaccessible state is treated as stopped.
        m_explicitStop = exists == 0 || errno != ENOENT;
    }
}

bool CommandArbiter::persistExplicitStop(bool stopped)
{
    if (m_stopStateFile.empty()) return true;
    if (!stopped) return ::unlink(m_stopStateFile.c_str()) == 0 || errno == ENOENT;
    const int fd = ::open(m_stopStateFile.c_str(), O_WRONLY | O_CREAT | O_CLOEXEC, 0600);
    if (fd < 0) return false;
    return ::close(fd) == 0;
}

bool CommandArbiter::activateSession(std::uint64_t session)
{
    if (session == 0)
        return false;

    std::lock_guard lock(m_mutex);
    m_activeSession = session;
    m_lastSequence = 0;
    m_action.reset();
    clearMotionLocked();
    m_estopped = m_explicitStop;
    return true;
}

void CommandArbiter::revokeSession(std::uint64_t session)
{
    std::lock_guard lock(m_mutex);
    if (session != m_activeSession)
        return;

    m_activeSession = 0;
    m_lastSequence = 0;
    m_action.reset();
    clearMotionLocked();
}

void CommandArbiter::forceEstop()
{
    std::lock_guard lock(m_mutex);
    m_explicitStop = true;
    if (!persistExplicitStop(true))
        std::fprintf(stderr, "Unable to persist SDK stop state\n");
    m_estopped = true;
    m_action.reset();
    clearMotionLocked();
}

void CommandArbiter::invalidateMotion()
{
    std::lock_guard lock(m_mutex);
    clearMotionLocked();
}

bool CommandArbiter::submitMotion(const MotionTarget &candidate, std::string &error)
{
    std::lock_guard lock(m_mutex);
    if (candidate.session == 0 || candidate.session != m_activeSession) {
        error = "inactive_session";
        return false;
    }
    if (m_estopped) {
        error = "estop_latched";
        return false;
    }
    if (candidate.sequence <= m_lastSequence) {
        error = "stale_sequence";
        return false;
    }
    if (candidate.expiresAt <= candidate.receivedAt
        || candidate.expiresAt - candidate.receivedAt > std::chrono::milliseconds(500)) {
        error = "invalid_lease";
        return false;
    }
    if (!finiteAndBounded(candidate)) {
        error = "invalid_motion";
        return false;
    }
    if ((m_action || m_actionInFlight)
        && (candidate.forward != 0.0F || candidate.lateral != 0.0F || candidate.yawRate != 0.0F)) {
        error = "action_busy";
        return false;
    }

    m_lastSequence = candidate.sequence;
    m_motion = candidate;
    return true;
}

bool CommandArbiter::submitAction(const ActionTarget &candidate, std::string &error)
{
    std::lock_guard lock(m_mutex);
    if (candidate.session == 0 || candidate.session != m_activeSession) {
        error = "inactive_session";
        return false;
    }
    if (candidate.sequence <= m_lastSequence) {
        error = "stale_sequence";
        return false;
    }
    if (candidate.action == RobotAction::ClearEstop && m_stopAction) {
        error = "stop_pending";
        return false;
    }
    if (candidate.action != RobotAction::SoftEstop && (m_action || m_actionInFlight)) {
        error = "action_busy";
        return false;
    }
    if (m_estopped && candidate.action != RobotAction::ClearEstop
        && candidate.action != RobotAction::SoftEstop) {
        error = "estop_latched";
        return false;
    }

    if (candidate.action == RobotAction::ClearEstop && !persistExplicitStop(false)) {
        error = "stop_state_persistence_failed";
        return false;
    }
    m_lastSequence = candidate.sequence;
    clearMotionLocked();

    if (candidate.action == RobotAction::SoftEstop) {
        m_explicitStop = true;
        const bool persisted = persistExplicitStop(true);
        m_estopped = true;
        m_action.reset();
        if (!m_stopAction)
            m_stopAction = candidate;
        if (!persisted) {
            error = "stop_state_persistence_failed";
            return false;
        }
        return true;
    } else if (candidate.action == RobotAction::ClearEstop) {
        m_explicitStop = false;
        m_estopped = false;
    }

    m_action = candidate;
    return true;
}

std::optional<MotionTarget> CommandArbiter::currentMotion(Clock::time_point now) const
{
    std::lock_guard lock(m_mutex);
    if (m_estopped || !m_motion || now >= m_motion->expiresAt)
        return std::nullopt;
    return m_motion;
}

std::optional<ActionTarget> CommandArbiter::takeAction()
{
    std::lock_guard lock(m_mutex);
    if (m_stopAction) {
        if (m_stopInFlight)
            return std::nullopt;
        m_stopInFlight = true;
        return m_stopAction;
    }
    auto result = m_action;
    m_action.reset();
    if (result)
        m_actionInFlight = true;
    return result;
}

void CommandArbiter::completeAction()
{
    std::lock_guard lock(m_mutex);
    m_actionInFlight = false;
}

void CommandArbiter::completeStop(bool dispatched)
{
    std::lock_guard lock(m_mutex);
    if (!m_stopInFlight)
        return;
    if (dispatched)
        m_stopAction.reset();
    m_stopInFlight = false;
}

bool CommandArbiter::estopped() const
{
    std::lock_guard lock(m_mutex);
    return m_estopped;
}

std::uint64_t CommandArbiter::activeSession() const
{
    std::lock_guard lock(m_mutex);
    return m_activeSession;
}

long CommandArbiter::commandAgeMs(Clock::time_point now) const
{
    std::lock_guard lock(m_mutex);
    if (!m_motion)
        return -1;
    return std::chrono::duration_cast<std::chrono::milliseconds>(now - m_motion->receivedAt).count();
}

void CommandArbiter::clearMotionLocked()
{
    m_motion.reset();
}

} // namespace duojin::remote
