#include "command_arbiter.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <string>
#include <unistd.h>

using namespace std::chrono_literals;
using duojin::remote::ActionTarget;
using duojin::remote::CommandArbiter;
using duojin::remote::MotionMode;
using duojin::remote::MotionTarget;
using duojin::remote::RobotAction;

int main()
{
    CommandArbiter arbiter;
    const auto now = CommandArbiter::Clock::now();
    assert(arbiter.activateSession(7));

    std::string error;
    MotionTarget blocked{7, 1, MotionMode::Normal, 0.2F, 0.0F, 0.0F,
                         now, now + 300ms};
    assert(!arbiter.estopped());
    assert(arbiter.submitMotion(blocked, error));

    {
        CommandArbiter limits;
        assert(limits.activateSession(1));
        MotionTarget target{1, 1, MotionMode::Normal, 1.5F, -1.0F, 1.8F, now, now + 250ms};
        assert(limits.submitMotion(target, error));
        target.sequence++;
        target.forward = -1.5F;
        target.lateral = 1.0F;
        target.yawRate = -1.8F;
        assert(limits.submitMotion(target, error));
        target.sequence++;
        for (auto axis : {&MotionTarget::forward, &MotionTarget::lateral, &MotionTarget::yawRate}) {
            auto outside = target;
            outside.*axis *= 1.001F;
            assert(!limits.submitMotion(outside, error) && error == "invalid_motion");
        }
    }

    ActionTarget clear{7, 2, RobotAction::ClearEstop};
    assert(arbiter.submitAction(clear, error));
    assert(!arbiter.estopped());
    assert(arbiter.takeAction()->action == RobotAction::ClearEstop);
    arbiter.completeAction();

    MotionTarget first{7, 3, MotionMode::Normal, 0.4F, 0.1F, -0.2F,
                       now, now + 300ms};
    assert(arbiter.submitMotion(first, error));
    assert(arbiter.currentMotion(now + 20ms)->sequence == 3);

    MotionTarget invalid{7, 4, MotionMode::Normal, NAN, 0.0F, 0.0F,
                         now, now + 300ms};
    assert(!arbiter.submitMotion(invalid, error));
    assert(arbiter.currentMotion(now + 20ms)->sequence == 3);

    MotionTarget replacement{7, 5, MotionMode::Normal, -0.3F, 0.0F, 0.4F,
                             now + 30ms, now + 330ms};
    assert(arbiter.submitMotion(replacement, error));
    assert(arbiter.currentMotion(now + 40ms)->sequence == 5);
    assert(!arbiter.currentMotion(now + 400ms));

    MotionTarget active{7, 6, MotionMode::Normal, 0.5F, 0.0F, 0.0F,
                        now + 41ms, now + 291ms};
    assert(arbiter.submitMotion(active, error));
    MotionTarget neutral{7, 7, MotionMode::Normal, 0.0F, 0.0F, 0.0F,
                         now + 42ms, now + 292ms};
    assert(arbiter.submitMotion(neutral, error));
    assert(arbiter.currentMotion(now + 43ms)->sequence == 7);
    assert(std::abs(arbiter.currentMotion(now + 43ms)->forward) < 0.001F);

    MotionTarget climb{7, 8, MotionMode::Climb, 0.6F, 0.1F, -0.2F,
                       now + 50ms, now + 350ms};
    assert(arbiter.submitMotion(climb, error));
    assert(arbiter.currentMotion(now + 60ms)->mode == MotionMode::Climb);

    MotionTarget unsafeClimb{7, 9, MotionMode::Climb, 1.1F, 0.0F, 0.0F,
                             now + 70ms, now + 370ms};
    assert(!arbiter.submitMotion(unsafeClimb, error));
    assert(error == "invalid_motion");

    ActionTarget stay{7, 10, RobotAction::StayMode};
    assert(arbiter.submitAction(stay, error));
    const MotionTarget busyMotion{7, 11, MotionMode::Normal, 0.2F, 0.0F, 0.0F,
                                  now + 70ms, now + 370ms};
    assert(!arbiter.submitMotion(busyMotion, error));
    assert(error == "action_busy");
    assert(!arbiter.submitAction({7, 11, RobotAction::StandUp}, error));
    assert(error == "action_busy");
    assert(arbiter.takeAction()->action == RobotAction::StayMode);
    assert(!arbiter.submitMotion(busyMotion, error));
    assert(error == "action_busy");
    assert(!arbiter.submitAction({7, 11, RobotAction::StandUp}, error));
    assert(!arbiter.takeAction());
    arbiter.completeAction();

    {
        CommandArbiter concurrent;
        assert(concurrent.activateSession(80));
        assert(concurrent.submitAction({80, 1, RobotAction::StandUp}, error));
        const MotionTarget neutralDuringAction{80, 2, MotionMode::Normal, 0.0F, 0.0F, 0.0F,
                                               now, now + 300ms};
        assert(concurrent.submitMotion(neutralDuringAction, error));
        const MotionTarget movingDuringAction{80, 3, MotionMode::Normal, 0.2F, 0.0F, 0.0F,
                                              now, now + 300ms};
        assert(!concurrent.submitMotion(movingDuringAction, error));
        assert(error == "action_busy");
        assert(concurrent.currentMotion(now)->forward == 0.0F);
    }

    ActionTarget estop{7, 11, RobotAction::SoftEstop};
    assert(arbiter.submitAction(estop, error));
    assert(arbiter.estopped());
    assert(!arbiter.currentMotion(now + 50ms));

    arbiter.revokeSession(7);
    assert(arbiter.activeSession() == 0);
    assert(arbiter.activateSession(8));
    assert(arbiter.estopped()); // A real STOP survives a replacement session.
    MotionTarget oldSession{7, 12, MotionMode::Normal, 0.1F, 0.0F, 0.0F,
                            now, now + 300ms};
    assert(!arbiter.submitMotion(oldSession, error));
    assert(error == "inactive_session");

    // A STOP is an obligation to the robot, not a replaceable latest action.
    assert(arbiter.submitAction({8, 1, RobotAction::SoftEstop}, error));
    assert(!arbiter.submitAction({8, 2, RobotAction::ClearEstop}, error));
    assert(error == "stop_pending");
    arbiter.revokeSession(8);
    assert(arbiter.activateSession(9));
    assert(!arbiter.submitAction({9, 1, RobotAction::ClearEstop}, error));
    auto stop = arbiter.takeAction();
    assert(stop && stop->action == RobotAction::SoftEstop);
    assert(!arbiter.submitAction({9, 1, RobotAction::ClearEstop}, error));
    arbiter.completeStop(false);
    stop = arbiter.takeAction();
    assert(stop && stop->action == RobotAction::SoftEstop);
    arbiter.completeStop(true);
    assert(arbiter.submitAction({9, 1, RobotAction::ClearEstop}, error));
    char stopPath[] = "/tmp/dpilot-stop-test-XXXXXX";
    const int fd = mkstemp(stopPath);
    assert(fd >= 0 && close(fd) == 0 && unlink(stopPath) == 0);
    {
        CommandArbiter persistent(stopPath);
        assert(persistent.activateSession(1) && !persistent.estopped());
        assert(persistent.submitAction({1, 1, RobotAction::SoftEstop}, error));
    }
    {
        CommandArbiter persistent(stopPath);
        assert(persistent.activateSession(2) && persistent.estopped());
        assert(persistent.submitAction({2, 1, RobotAction::ClearEstop}, error));
    }
    {
        CommandArbiter persistent(stopPath);
        assert(persistent.activateSession(3) && !persistent.estopped());
    }
    {
        CommandArbiter inaccessible("/tmp");
        assert(inaccessible.activateSession(4) && inaccessible.estopped());
        assert(!inaccessible.submitAction({4, 1, RobotAction::ClearEstop}, error));
        assert(inaccessible.estopped());
    }
    return 0;
}
