#pragma once

#include "gateway_config.h"

#include <condition_variable>
#include <cstdint>
#include <mutex>
#include <netinet/in.h>
#include <optional>
#include <string>
#include <thread>
#include <vector>

namespace duojin::remote {

class ValveRelay final
{
public:
    struct Result {
        std::uint64_t session = 0;
        std::uint64_t sequence = 0;
        bool accepted = false;
        std::string error;
    };

    explicit ValveRelay(const GatewayConfig &config);
    ~ValveRelay();

    ValveRelay(const ValveRelay &) = delete;
    ValveRelay &operator=(const ValveRelay &) = delete;

    bool submitCommand(char command, std::uint64_t session,
                       std::uint64_t sequence, std::string &error);
    std::vector<Result> takeResults();

private:
    struct Command {
        char value = 0;
        std::uint64_t session = 0;
        std::uint64_t sequence = 0;
    };

    void workerLoop();
    bool sendCommand(const Command &command, std::string &error);

    int m_socket = -1;
    sockaddr_in m_address{};
    std::string m_token;
    std::mutex m_mutex;
    std::condition_variable m_condition;
    std::optional<Command> m_pending;
    std::vector<Result> m_results;
    bool m_running = true;
    std::thread m_worker;
};

} // namespace duojin::remote
