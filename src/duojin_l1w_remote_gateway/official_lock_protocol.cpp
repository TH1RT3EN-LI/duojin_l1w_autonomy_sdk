#include "official_lock_protocol.h"

#include <nlohmann/json.hpp>

namespace duojin::remote::official_lock {

std::string encode(Command command)
{
    int value;
    switch (command) {
    case Command::SelectRemote: value = 170; break;
    case Command::SelectSdk: value = 179; break;
    case Command::Lock: value = 155; break;
    default: return {};
    }
    return nlohmann::json{{"cmd", value}, {"type", "cmd"}}.dump();
}

int repetitions(Command command)
{
    switch (command) {
    case Command::Lock: return 5;
    case Command::SelectRemote:
    case Command::SelectSdk: return 1;
    default: return 0;
    }
}

std::optional<Feedback> decodeFeedback(std::string_view bytes)
{
    const auto json = nlohmann::json::parse(bytes.begin(), bytes.end(), nullptr, false);
    if (!json.is_object() || json.value("type", nlohmann::json()) != "feedback")
        return std::nullopt;

    Feedback result;
    if (const auto it = json.find("function"); it != json.end() && it->is_string()) {
        const auto &value = it->get_ref<const std::string &>();
        if (value == "remote") result.owner = ControlOwner::Remote;
        else if (value == "sdk") result.owner = ControlOwner::Sdk;
        else result.owner = ControlOwner::Other;
    }
    if (const auto it = json.find("control_mode"); it != json.end() && it->is_string()) {
        const auto &value = it->get_ref<const std::string &>();
        if (value == "lock") result.lock = LockState::Locked;
        else if (value == "stand_up" || value == "stand_down" || value == "rl"
                 || value == "stay")
            result.lock = LockState::Unlocked;
    }
    return result;
}

} // namespace duojin::remote::official_lock
