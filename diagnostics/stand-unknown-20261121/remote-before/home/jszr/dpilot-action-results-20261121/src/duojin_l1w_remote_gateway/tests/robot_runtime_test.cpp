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
    check(secondArbiter.submitAction({2, 3, RobotAction::CrawlPosture}, error), "crawl action rejected");
    for (int i = 0; i < 150 && second.telemetry().actionStatus != "crawl_accepted"; ++i)
        std::this_thread::sleep_for(10ms);
    check(second.telemetry().actionStatus == "crawl_accepted", "crawl not accepted");
    const auto now = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({2, 4, MotionMode::Normal, 0.2F, 0.7F, 1.5F, now, now + 500ms}, error), "crawl stick rejected");
    check(waitEvent("crawl:move"), "crawl action did not route stick to SDK crawl");
    const auto velocity = fake_sdk::lastCrawl();
    check(velocity.x == 0.2F && velocity.y == 0.5F && velocity.yaw == 1.0F, "crawl SDK velocity limits not enforced");
    secondArbiter.revokeSession(2);
    check(waitEvent("cancel_crawl"), "crawl mode survived session loss");
    check(secondArbiter.activateSession(3), "replacement session failed");
    check(secondArbiter.submitAction({3, 1, RobotAction::ClearEstop}, error), "replacement clear failed");
    std::this_thread::sleep_for(80ms);
    const auto next = CommandArbiter::Clock::now();
    check(secondArbiter.submitMotion({3, 2, MotionMode::Normal, 0.2F, 0.1F, 0.1F, next, next + 500ms}, error), "replacement motion rejected");
    check(waitEvent("normal:move"), "new session did not return to normal SDK motion");
    second.stop();
    std::cout << "runtime modes, stop transitions and passive state passed\n";
}
