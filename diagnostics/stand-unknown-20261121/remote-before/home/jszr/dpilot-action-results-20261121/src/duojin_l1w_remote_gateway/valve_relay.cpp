#include "valve_relay.h"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <cerrno>
#include <cstring>
#include <pthread.h>
#include <stdexcept>
#include <sys/socket.h>
#include <sys/time.h>
#include <unistd.h>

#include <utility>

namespace duojin::remote {

ValveRelay::ValveRelay(const GatewayConfig &config)
    : m_token(config.valveRelayToken)
{
    m_socket = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (m_socket < 0)
        throw std::runtime_error("failed to create valve relay socket");

    timeval timeout{};
    // The ESP32 acknowledges only after its 200 ms relay pulse has completed.
    // Keep this outer timeout longer than the RK relay's 1.0 s serial timeout.
    timeout.tv_sec = 1;
    timeout.tv_usec = 250000;
    ::setsockopt(m_socket, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));

    m_address.sin_family = AF_INET;
    m_address.sin_port = htons(config.valveRelayPort);
    if (::inet_pton(AF_INET, config.valveRelayAddress.c_str(),
                    &m_address.sin_addr) != 1) {
        ::close(m_socket);
        m_socket = -1;
        throw std::runtime_error("invalid valve relay address");
    }
    m_worker = std::thread(&ValveRelay::workerLoop, this);
}

ValveRelay::~ValveRelay()
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_running = false;
    }
    m_condition.notify_one();
    if (m_worker.joinable())
        m_worker.join();
    if (m_socket >= 0)
        ::close(m_socket);
}

bool ValveRelay::submitCommand(char command, std::uint64_t session,
                               std::uint64_t sequence, std::string &error)
{
    if (command != 'W' && command != 'S') {
        error = "invalid_valve_command";
        return false;
    }
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_pending) {
            m_results.push_back({m_pending->session, m_pending->sequence, false,
                                 "valve_command_superseded"});
        }
        m_pending = Command{command, session, sequence};
    }
    m_condition.notify_one();
    error.clear();
    return true;
}

std::vector<ValveRelay::Result> ValveRelay::takeResults()
{
    std::lock_guard<std::mutex> lock(m_mutex);
    std::vector<Result> results;
    results.swap(m_results);
    return results;
}

void ValveRelay::workerLoop()
{
    ::pthread_setname_np(::pthread_self(), "l1w-valve");
    while (true) {
        Command command;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_condition.wait(lock, [this] { return !m_running || m_pending.has_value(); });
            if (!m_running && !m_pending)
                return;
            command = *m_pending;
            m_pending.reset();
        }
        std::string error;
        const bool accepted = sendCommand(command, error);
        {
            std::lock_guard<std::mutex> lock(m_mutex);
            m_results.push_back({command.session, command.sequence, accepted,
                                 std::move(error)});
        }
    }
}

bool ValveRelay::sendCommand(const Command &command, std::string &error)
{
    const nlohmann::json message = {
        {"token", m_token},
        {"seq", command.sequence},
        {"command", std::string(1, command.value)}
    };
    const std::string payload = message.dump();
    const ssize_t sent = ::sendto(m_socket, payload.data(), payload.size(), MSG_NOSIGNAL,
                                  reinterpret_cast<const sockaddr *>(&m_address),
                                  sizeof(m_address));
    if (sent != static_cast<ssize_t>(payload.size())) {
        error = "valve_relay_unavailable";
        return false;
    }

    char responseBuffer[512];
    sockaddr_in sender{};
    socklen_t senderLength = sizeof(sender);
    const ssize_t received = ::recvfrom(
        m_socket, responseBuffer, sizeof(responseBuffer), 0,
        reinterpret_cast<sockaddr *>(&sender), &senderLength);
    if (received <= 0 || sender.sin_addr.s_addr != m_address.sin_addr.s_addr
        || sender.sin_port != m_address.sin_port) {
        error = "valve_relay_unavailable";
        return false;
    }
    try {
        const auto response = nlohmann::json::parse(
            responseBuffer, responseBuffer + received);
        if (!response.value("accepted", false)
            || response.value("seq", std::uint64_t{0}) != command.sequence) {
            error = response.value("reason", "valve_relay_unavailable");
            return false;
        }
    } catch (...) {
        error = "valve_relay_unavailable";
        return false;
    }
    error.clear();
    return true;
}

} // namespace duojin::remote
