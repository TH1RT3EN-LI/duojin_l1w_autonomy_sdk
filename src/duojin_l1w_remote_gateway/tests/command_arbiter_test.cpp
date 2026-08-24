#include "command_arbiter.h"

#include <cassert>
#include <chrono>
#include <cmath>
#include <string>

using namespace std::chrono_literals;
using duojin::remote::ActionTarget;
using duojin::remote::CommandArbiter;
using duojin::remote::MotionTarget;
using duojin::remote::RobotAction;

int main()
{
    CommandArbiter arbiter;
    const auto now = CommandArbiter::Clock::now();
    assert(arbiter.activateSession(7));

    std::string error;
    MotionTarget blocked{7, 1, 0.2F, 0.0F, 0.0F,
                         now, now + 300ms};
    assert(!arbiter.submitMotion(blocked, error));
    assert(error == "estop_latched");

    ActionTarget clear{7, 2, RobotAction::ClearEstop};
    assert(arbiter.submitAction(clear, error));
    assert(!arbiter.estopped());
    assert(arbiter.takeAction()->action == RobotAction::ClearEstop);

    MotionTarget first{7, 3, 0.4F, 0.1F, -0.2F,
                       now, now + 300ms};
    assert(arbiter.submitMotion(first, error));
    assert(arbiter.currentMotion(now + 20ms)->sequence == 3);

    MotionTarget invalid{7, 4, NAN, 0.0F, 0.0F,
                         now, now + 300ms};
    assert(!arbiter.submitMotion(invalid, error));
    assert(arbiter.currentMotion(now + 20ms)->sequence == 3);

    MotionTarget replacement{7, 5, -0.3F, 0.0F, 0.4F,
                             now + 30ms, now + 330ms};
    assert(arbiter.submitMotion(replacement, error));
    assert(arbiter.currentMotion(now + 40ms)->sequence == 5);
    assert(!arbiter.currentMotion(now + 400ms));

    MotionTarget active{7, 6, 0.5F, 0.0F, 0.0F,
                        now + 41ms, now + 291ms};
    assert(arbiter.submitMotion(active, error));
    MotionTarget neutral{7, 7, 0.0F, 0.0F, 0.0F,
                         now + 42ms, now + 292ms};
    assert(arbiter.submitMotion(neutral, error));
    assert(arbiter.currentMotion(now + 43ms)->sequence == 7);
    assert(std::abs(arbiter.currentMotion(now + 43ms)->forward) < 0.001F);

    MotionTarget motion{7, 8, 0.6F, 0.1F, -0.2F,
                       now + 50ms, now + 350ms};
    assert(arbiter.submitMotion(motion, error));

    MotionTarget unsafeMotion{7, 9, 1.3F, 0.0F, 0.0F,
                             now + 70ms, now + 370ms};
    assert(!arbiter.submitMotion(unsafeMotion, error));
    assert(error == "invalid_motion");

    ActionTarget stay{7, 10, RobotAction::StayMode};
    assert(arbiter.submitAction(stay, error));
    assert(arbiter.takeAction()->action == RobotAction::StayMode);
    assert(!arbiter.takeAction());

    ActionTarget estop{7, 11, RobotAction::SoftEstop};
    assert(arbiter.submitAction(estop, error));
    assert(arbiter.estopped());
    assert(!arbiter.currentMotion(now + 50ms));

    arbiter.revokeSession(7);
    assert(arbiter.activeSession() == 0);
    assert(arbiter.activateSession(8));
    MotionTarget oldSession{7, 12, 0.1F, 0.0F, 0.0F,
                            now, now + 300ms};
    assert(!arbiter.submitMotion(oldSession, error));
    assert(error == "inactive_session");
    return 0;
}
