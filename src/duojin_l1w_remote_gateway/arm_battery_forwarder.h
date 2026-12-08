#pragma once

#include <chrono>
#include <condition_variable>
#include <mutex>
#include <string>
#include <thread>
#include <nlohmann/json.hpp>

namespace duojin::remote {
// Best-effort snapshots only; the gateway's control and serial loop never waits
// for this worker or for the arm connection.
class ArmBatteryForwarder final {
public:
    explicit ArmBatteryForwarder(std::string socketPath);
    ~ArmBatteryForwarder();
    ArmBatteryForwarder(const ArmBatteryForwarder &) = delete;
    ArmBatteryForwarder &operator=(const ArmBatteryForwarder &) = delete;
    void submit(nlohmann::json snapshot);
private:
    void run();
    void send(const nlohmann::json &snapshot);
    std::string m_path;
    std::mutex m_mutex;
    std::condition_variable m_changed;
    nlohmann::json m_latest = nlohmann::json::object();
    std::chrono::steady_clock::time_point m_updated{};
    bool m_stopping = false;
    std::thread m_worker;
};
}
