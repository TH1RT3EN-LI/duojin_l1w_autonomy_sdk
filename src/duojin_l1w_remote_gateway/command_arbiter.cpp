#include "command_arbiter.h"

#include <cmath>

namespace duojin::remote {
namespace {

bool finiteAndBounded(const MotionTarget &target)
{
    if (!std::isfinite(target.forward) || !std::isfinite(target.lateral)
        || !std::isfinite(target.yawRate)) {
        return false;
    }

    return std::abs(target.forward) <= 1.2F
        && std::abs(target.lateral) <= 0.7F
        && std::abs(target.yawRate) <= 1.5F;
}

} // namespace

bool CommandArbiter::activateSession(std::uint64_t session)
{
    if (session == 0)
        return false;

    std::lock_guard lock(m_mutex);
    m_activeSession = session;
    m_lastSequence = 0;
    m_action.reset();
    clearMotionLocked();
    m_estopped = true;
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
    m_estopped = true;
    m_action.reset();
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
    if (m_estopped && candidate.action != RobotAction::ClearEstop
        && candidate.action != RobotAction::SoftEstop) {
        error = "estop_latched";
        return false;
    }

    m_lastSequence = candidate.sequence;
    clearMotionLocked();

    if (candidate.action == RobotAction::SoftEstop)
        m_estopped = true;
    else if (candidate.action == RobotAction::ClearEstop)
        m_estopped = false;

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
    auto result = m_action;
    m_action.reset();
    return result;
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
