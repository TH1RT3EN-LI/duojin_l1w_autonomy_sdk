#pragma once

#include <optional>
#include <string>
#include <string_view>

namespace duojin::remote::official_lock {

enum class Command { SelectRemote, SelectSdk, Lock };
enum class ControlOwner { Remote, Sdk, Other, Unknown };
// Unlocked means only that feedback names a recognized non-lock control mode.
// It does not establish motion readiness, freshness, or message authenticity.
enum class LockState { Locked, Unlocked, Unknown };

struct Feedback {
    ControlOwner owner = ControlOwner::Unknown;
    LockState lock = LockState::Unknown;
};

std::string encode(Command command);
int repetitions(Command command);
std::optional<Feedback> decodeFeedback(std::string_view bytes);

} // namespace duojin::remote::official_lock
