#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <nlohmann/json.hpp>

namespace duojin::remote {

// Reads the existing battery_diagnostic serial output without blocking control.
class BatteryBoxReader final {
public:
    explicit BatteryBoxReader(std::string device);
    ~BatteryBoxReader();
    BatteryBoxReader(const BatteryBoxReader &) = delete;
    BatteryBoxReader &operator=(const BatteryBoxReader &) = delete;
    void poll();
    nlohmann::json snapshot() const;
    bool setD7Level(bool high, std::uint32_t id, std::string &error);
    struct CommandResult { std::uint32_t id; bool accepted; };
    std::optional<CommandResult> takeCommandResult();
private:
    void closeDevice();
    void consume(const std::string &line);
    std::string m_device;
    std::string m_buffer;
    std::string m_reason = "disconnected";
    int m_fd = -1;
    bool m_discardLine = false;
    bool m_valid = false;
    bool m_d7Known = false;
    bool m_d7High = false;
    bool m_controlKnown = false;
    std::uint32_t m_pendingId = 0;
    bool m_pendingHigh = false;
    std::optional<CommandResult> m_commandResult;
    std::chrono::steady_clock::time_point m_controlTime{};
    std::chrono::steady_clock::time_point m_commandDeadline{};
    double m_voltage = 0, m_shunt = 0, m_current = 0, m_power = 0;
    std::chrono::steady_clock::time_point m_sampleTime{};
    std::chrono::steady_clock::time_point m_d7Time{};
    std::chrono::steady_clock::time_point m_nextOpen{};
};

}
