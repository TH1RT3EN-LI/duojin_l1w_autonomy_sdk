#include "official_lock_protocol.h"

#include <cstdlib>
#include <iostream>
#include <tuple>
#include <nlohmann/json.hpp>

using namespace duojin::remote::official_lock;

static void require(bool condition, const char *message)
{
    if (!condition) {
        std::cerr << message << '\n';
        std::exit(1);
    }
}

int main()
{
    for (const auto &[command, code, count] : {
             std::tuple{Command::SelectRemote, 170, 1},
             std::tuple{Command::SelectSdk, 179, 1},
             std::tuple{Command::Lock, 155, 5}}) {
        const auto packet = nlohmann::json::parse(encode(command));
        require(packet == nlohmann::json{{"type", "cmd"}, {"cmd", code}}, "wrong command packet");
        require(repetitions(command) == count, "wrong command repetitions");
    }
    require(encode(static_cast<Command>(999)).empty(), "unknown command encoded");
    require(repetitions(static_cast<Command>(999)) == 0, "unknown command repeats");
    const auto locked = decodeFeedback(R"({"type":"feedback","function":"remote","control_mode":"lock"})");
    require(locked && locked->owner == ControlOwner::Remote && locked->lock == LockState::Locked,
            "lock feedback not decoded");
    const auto standing = decodeFeedback(R"({"type":"feedback","function":"sdk","control_mode":"stand_up"})");
    require(standing && standing->owner == ControlOwner::Sdk && standing->lock == LockState::Unlocked,
            "standing feedback not decoded");
    const auto unknown = decodeFeedback(R"({"type":"feedback","function":"other","control_mode":"future_mode"})");
    require(unknown && unknown->owner == ControlOwner::Other && unknown->lock == LockState::Unknown,
            "unknown mode treated as confirmed");
    const auto missing = decodeFeedback(R"({"type":"feedback","function":4,"control_mode":null})");
    require(missing && missing->owner == ControlOwner::Unknown && missing->lock == LockState::Unknown,
            "invalid fields treated as confirmed");
    for (const auto *mode : {"emergency", "init"}) {
        const auto packet = nlohmann::json{{"type", "feedback"}, {"function", "remote"}, {"control_mode", mode}};
        const auto feedback = decodeFeedback(packet.dump());
        require(feedback && feedback->lock == LockState::Unknown,
                "emergency or initialization mode treated as motion-ready");
    }
    require(!decodeFeedback("not json"), "invalid JSON accepted");
    require(!decodeFeedback(R"({"type":[],"control_mode":"lock"})"), "invalid type accepted");
    require(!decodeFeedback(R"({"type":"battery","control_mode":"lock"})"), "wrong message type accepted");
    std::cout << "official lock codec passed; source identity and freshness are caller responsibilities\n";
}
