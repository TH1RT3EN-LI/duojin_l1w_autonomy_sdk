#include "command_arbiter.h"
#include "fake_robot_sdk.h"
#include "robot_runtime.h"
#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

using namespace duojin::remote;
using namespace std::chrono_literals;

static void check(bool value, const char *message)
{
    if (!value) { std::cerr << message << '\n'; std::exit(1); }
}
static bool waitEvent(const std::string &event)
{
    for (int i = 0; i < 150; ++i) {
        const auto events = fake_sdk::events();
        if (std::find(events.begin(), events.end(), event) != events.end()) return true;
        std::this_thread::sleep_for(10ms);
    }
    return false;
}
static std::size_t indexOf(const std::vector<std::string> &events, const std::string &value)
{
    auto it = std::find(events.begin(), events.end(), value);
    check(it != events.end(), ("missing event " + value).c_str());
    return std::size_t(it - events.begin());
}
int main()
{
    {
        CommandArbiter pending;
        std::string error;
        check(pending.activateSession(10), "pending session failed");
        check(pending.submitAction({10, 1, RobotAction::SoftEstop}, error), "pending stop rejected");
        pending.revokeSession(10);
        check(pending.activateSession(11), "replacement session failed");
        check(!pending.submitAction({11, 1, RobotAction::ClearEstop}, error), "clear replaced pending stop");
        GatewayConfig pendingConfig;
        pendingConfig.localIp = pendingConfig.robotIp = "127.0.0.1";
        fake_sdk::failNextPassive();
        RobotRuntime pendingRuntime(pending, pendingConfig);
        pendingRuntime.start();
        check(waitEvent("passive:throw"), "passive failure not injected");
        check(waitEvent("passive"), "pending stop was not retried");
        pendingRuntime.stop();
        fake_sdk::reset();
    }
    CommandArbiter arbiter;
    GatewayConfig config;
    config.localIp = "127.0.0.1";
    config.robotIp = "127.0.0.1";
    RobotRuntime runtime(arbiter, config);
    runtime.start();
    check(waitEvent("init"), "SDK did not initialize");
    std::this_thread::sleep_for(160ms);
    auto idle = fake_sdk::events();
    check(idle.size() == 1, "idle state sent a motion or action command");
    check(runtime.telemetry().sdkConnected, "connected SDK not reported");
    check(runtime.telemetry().actionStatus != "sdk_initializing", "stale SDK initialization status");
    check(arbiter.activateSession(1), "session activation failed");
    std::string error;
    check(arbiter.submitAction({1, 1, RobotAction::ClearEstop}, error), "clear failed");
    for (int i = 0; i < 150 && runtime.telemetry().actionStatus != "estop_cleared"; ++i)
        std::this_thread::sleep_for(10ms);
    check(runtime.telemetry().actionStatus == "estop_cleared", "clear was not processed");
    fake_sdk::failNextStand();
    check(arbiter.submitAction({1, 2, RobotAction::StandUp}, error), "stand enqueue rejected");
    for (int i = 0; i < 150 && runtime.telemetry().error != "sdk_action_error_12295"; ++i)
        std::this_thread::sleep_for(10ms);
    check(runtime.telemetry().error == "sdk_action_error_12295", "stand SDK error not reported");
    check(arbiter.submitAction({1, 3, RobotAction::StandUp}, error), "stand enqueue rejected");
    for (int i = 0; i < 150 && runtime.telemetry().actionStatus != "stand_up_accepted"; ++i)
        std::this_thread::sleep_for(10ms);
    check(runtime.telemetry().actionStatus == "stand_up_accepted", "stand SDK acceptance missing");
    for (int i = 0; i < 150 && runtime.telemetry().actionResultSequence != 3; ++i)
        std::this_thread::sleep_for(10ms);
    check(runtime.telemetry().actionResultSession == 1 && runtime.telemetry().actionResultSequence == 3
              && runtime.telemetry().actionResultAccepted, "stand result not correlated to its request");
    check(waitEvent("stand"), "stand did not use the SDK");
    auto submit = [&](std::uint64_t seq, MotionMode mode) {
        const auto now = CommandArbiter::Clock::now();
        MotionTarget target{1, seq, mode, 0.2F, 0.1F, 0.1F, now, now + 500ms};
        check(arbiter.submitMotion(target, error), "motion rejected");
    };
    fake_sdk::failNextMotion();
    submit(5, MotionMode::Normal);
    check(waitEvent("normal:rejected"), "motion error not injected");
    check(waitEvent("normal:move"), "normal motion missing");
    for (int i = 0; i < 150 && !runtime.telemetry().error.empty(); ++i)
        std::this_thread::sleep_for(10ms);
    check(runtime.telemetry().error.empty(), "recovered motion retained a stale error");
    fake_sdk::failNextStop();
    {
        const auto now = CommandArbiter::Clock::now();
        check(arbiter.submitMotion({1, 6, MotionMode::Normal, 0, 0, 0, now, now + 500ms}, error), "neutral rejected");
    }
    check(waitEvent("normal:stop:throw"), "stop failure not injected");
    check(waitEvent("normal:stop"), "failed neutral was not retried");
    submit(7, MotionMode::Crawl);
    check(waitEvent("crawl:move"), "crawl motion missing");
    submit(8, MotionMode::Climb);
    check(waitEvent("climb:move"), "climb motion missing");
    auto events = fake_sdk::events();
    check(indexOf(events, "normal:stop") < indexOf(events, "crawl:move"), "normal not stopped before crawl");
    check(indexOf(events, "crawl:stop") < indexOf(events, "cancel_crawl"), "crawl cancellation precedes stop");
    check(indexOf(events, "cancel_crawl") < indexOf(events, "climb:move"), "crawl not cancelled before climb");
    check(arbiter.submitAction({1, 9, RobotAction::SoftEstop}, error), "estop rejected");
    check(waitEvent("passive"), "passive command missing");
    events = fake_sdk::events();
    check(indexOf(events, "climb:stop") < indexOf(events, "cancel_climb"), "climb cancellation precedes stop");
    check(indexOf(events, "cancel_climb") < indexOf(events, "passive"), "climb not cancelled before passive");
    const auto passiveIndex = indexOf(events, "passive");
    std::this_thread::sleep_for(180ms);
    events = fake_sdk::events();
    check(events.size() == passiveIndex + 1, "command sent after passive transition");
    runtime.stop();
    fake_sdk::reset();
    {
        CommandArbiter emergencyArbiter;
        RobotRuntime emergency(emergencyArbiter, config);
        emergency.start();
        check(waitEvent("init"), "emergency SDK did not initialize");
        std::this_thread::sleep_for(160ms);
        check(emergencyArbiter.activateSession(20), "emergency session failed");
        check(emergencyArbiter.submitAction({20, 1, RobotAction::CrawlPosture}, error), "emergency crawl rejected");
        for (int i = 0; i < 150 && emergency.telemetry().actionResultSequence != 1; ++i)
            std::this_thread::sleep_for(10ms);
        check(emergency.telemetry().actionResultAccepted, "emergency crawl was not accepted");
        fake_sdk::failNextCancelCrawl();
        check(emergencyArbiter.submitAction({20, 2, RobotAction::SoftEstop}, error), "emergency stop rejected");
        check(waitEvent("passive"), "mode exit failure blocked emergency passive");
        const auto emergencyEvents = fake_sdk::events();
        const auto failure = indexOf(emergencyEvents, "cancel_crawl:throw");
        const auto passive = indexOf(emergencyEvents, "passive");
        check(passive == failure + 1, "emergency passive was delayed by a mode-exit retry");
        emergency.stop();
        fake_sdk::reset();
    }
    CommandArbiter secondArbiter;
    RobotRuntime second(secondArbiter, config);
    second.start();
    check(waitEvent("init"), "second SDK did not initialize");
    std::this_thread::sleep_for(160ms);
    check(secondArbiter.activateSession(2), "second session failed");
    check(secondArbiter.submitAction({2, 1, RobotAction::ClearEstop}, error), "second clear failed");
    std::this_thread::sleep_for(80ms);
    check(secondArbiter.submitAction({2, 2, RobotAction::LieDown}, error), "lie down rejected");
    check(waitEvent("lie_down"), "lie down did not use SDK");
    for (int i = 0; i < 150 && !second.telemetry().lieDownActive; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().lieDownActive, "lie-down state not reported");
    fake_sdk::setConnected(false);
    for (int i = 0; i < 150 && second.telemetry().sdkConnected; ++i)
        std::this_thread::sleep_for(10ms);
    check(!second.telemetry().sdkConnected, "lying disconnect not detected");
    fake_sdk::setConnected(true);
    for (int i = 0; i < 150 && !second.telemetry().sdkConnected; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().sdkConnected && second.telemetry().lieDownActive,
          "lying guard did not survive SDK reconnect");
    const auto lyingNow = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({2, 3, MotionMode::Normal, 0.2F, 0.0F, 0.0F,
                                      lyingNow, lyingNow + 500ms}, error), "lying test target rejected");
    for (int i = 0; i < 150 && second.telemetry().error != "lie_down_requires_stand"; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().error == "lie_down_requires_stand", "lying motion was not blocked");
    const auto lyingEvents = fake_sdk::events();
    check(std::find(lyingEvents.begin(), lyingEvents.end(), "normal:move") == lyingEvents.end(),
          "lying motion reached the SDK");
    check(secondArbiter.submitAction({2, 4, RobotAction::StandUp}, error), "stand after lie rejected");
    for (int i = 0; i < 150 && second.telemetry().actionResultSequence != 4; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().actionResultAccepted, "stand after lie was not accepted");
    check(secondArbiter.submitAction({2, 5, RobotAction::CrawlPosture}, error), "crawl action rejected");
    for (int i = 0; i < 150 && second.telemetry().actionStatus != "crawl_accepted"; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().actionStatus == "crawl_accepted", "crawl not accepted");
    for (int i = 0; i < 150 && second.telemetry().crawlSession != 2; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().crawlSession == 2, "accepted crawl not tied to its session");
    const auto now = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({2, 6, MotionMode::Normal, 0.2F, 0.7F, 1.5F, now, now + 500ms}, error), "crawl stick rejected");
    check(waitEvent("crawl:move"), "crawl action did not route stick to SDK crawl");
    const auto velocity = fake_sdk::lastCrawl();
    check(velocity.x == 0.2F && velocity.y == 0.5F && velocity.yaw == 1.0F, "crawl SDK velocity limits not enforced");
    fake_sdk::setConnected(false);
    for (int i = 0; i < 150 && second.telemetry().sdkConnected; ++i)
        std::this_thread::sleep_for(10ms);
    check(!second.telemetry().sdkConnected, "SDK disconnect was not detected");
    check(second.telemetry().crawlSession == 0, "SDK disconnect retained crawl session");
    const auto beforeReconnect = fake_sdk::events();
    const auto crawlMoves = std::count(beforeReconnect.begin(), beforeReconnect.end(), "crawl:move");
    const auto duringOutage = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({2, 7, MotionMode::Normal, 0.2F, 0.1F, 0.1F,
                                     duringOutage, duringOutage + 500ms}, error), "outage target rejected");
    fake_sdk::setConnected(true);
    for (int i = 0; i < 150 && !second.telemetry().sdkConnected; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().sdkConnected, "SDK reconnect was not detected");
    check(waitEvent("cancel_crawl"), "crawl mode was not left after SDK reconnect");
    const auto afterReconnect = fake_sdk::events();
    check(std::count(afterReconnect.begin(), afterReconnect.end(), "crawl:move") == crawlMoves,
          "outage target replayed after SDK reconnect");
    check(secondArbiter.submitAction({2, 8, RobotAction::CrawlPosture}, error), "re-enter crawl rejected");
    for (int i = 0; i < 150 && second.telemetry().actionResultSequence != 8; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().actionResultSequence == 8 && second.telemetry().actionResultAccepted,
          "crawl re-entry not accepted");
    const auto beforeRevocation = fake_sdk::events();
    const auto cancellations = std::count(beforeRevocation.begin(), beforeRevocation.end(), "cancel_crawl");
    fake_sdk::failNextCancelCrawl();
    secondArbiter.revokeSession(2);
    check(waitEvent("cancel_crawl:throw"), "mode exit failure not injected");
    for (int i = 0; i < 150; ++i) {
        const auto observed = fake_sdk::events();
        if (std::count(observed.begin(), observed.end(), "cancel_crawl") > cancellations) break;
        std::this_thread::sleep_for(10ms);
    }
    const auto afterRevocation = fake_sdk::events();
    check(std::count(afterRevocation.begin(), afterRevocation.end(), "cancel_crawl") > cancellations,
          "crawl mode survived session loss");
    for (int i = 0; i < 150 && second.telemetry().crawlSession != 0; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().crawlSession == 0, "crawl session remained active after disconnect");
    check(secondArbiter.activateSession(3), "replacement session failed");
    check(secondArbiter.submitAction({3, 1, RobotAction::ClearEstop}, error), "replacement clear failed");
    std::this_thread::sleep_for(80ms);
    const auto next = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({3, 2, MotionMode::Normal, 0.2F, 0.1F, 0.1F, next, next + 500ms}, error), "replacement motion rejected");
    check(waitEvent("normal:move"), "new session did not return to normal SDK motion");
    second.stop();
    std::cout << "runtime modes, stop transitions and passive state passed\n";
}
