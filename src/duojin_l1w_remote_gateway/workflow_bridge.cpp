#include "workflow_bridge.h"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <utility>

namespace duojin::remote {

WorkflowBridge::WorkflowBridge(std::string host, std::uint16_t port)
    : m_host(std::move(host)), m_port(port)
{
}

WorkflowBridge::~WorkflowBridge()
{
    stop();
}

void WorkflowBridge::start()
{
    bool expected = false;
    if (!m_running.compare_exchange_strong(expected, true))
        return;
    m_thread = std::thread(&WorkflowBridge::run, this);
}

void WorkflowBridge::stop()
{
    if (!m_running.exchange(false))
        return;
    m_wakeup.notify_all();
    if (m_thread.joinable())
        m_thread.join();
}

std::uint64_t WorkflowBridge::session() const
{
    std::lock_guard lock(m_mutex);
    return m_session;
}

bool WorkflowBridge::enqueueCommand(std::string message, std::uint64_t session)
{
    if (message.empty() || message.size() > 65536)
        return false;
    if (m_commands.size() >= 64)
        return false;
    m_commands.push_back({std::move(message), session});
    m_wakeup.notify_all();
    return true;
}

bool WorkflowBridge::sendCommand(std::string message)
{
    std::lock_guard lock(m_mutex);
    if (!m_connected.load() || m_updateOverflow)
        return false;
    return enqueueCommand(std::move(message), m_session);
}

bool WorkflowBridge::sendCommandAfter(std::string message,
                                      std::uint64_t previousSession)
{
    std::lock_guard lock(m_mutex);
    const std::uint64_t target = m_connected.load() && m_session > previousSession
        ? m_session : std::max(m_session + 1, previousSession + 1);
    return !m_updateOverflow && enqueueCommand(std::move(message), target);
}

std::vector<std::string> WorkflowBridge::takeUpdates()
{
    std::lock_guard lock(m_mutex);
    std::vector<std::string> result;
    result.reserve(m_updates.size());
    while (!m_updates.empty()) {
        auto &update = m_updates.front();
        if (update.snapshot) {
            const auto snapshot = m_snapshots.find(update.type);
            if (snapshot != m_snapshots.end())
                result.push_back(snapshot->second);
        } else {
            result.push_back(std::move(update.message));
        }
        m_updates.pop_front();
    }
    m_reliableUpdateCount = 0;
    return result;
}

bool WorkflowBridge::takeUpdateOverflow()
{
    std::lock_guard lock(m_mutex);
    const bool result = m_updateOverflow;
    m_updateOverflow = false;
    return result;
}

std::vector<std::string> WorkflowBridge::snapshots() const
{
    std::lock_guard lock(m_mutex);
    std::vector<std::string> result;
    result.reserve(m_snapshots.size());
    for (const auto &[type, message] : m_snapshots) {
        (void)type;
        result.push_back(message);
    }
    return result;
}

int WorkflowBridge::connectSocket() const
{
    const int result = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (result < 0)
        return -1;
    timeval timeout{};
    timeout.tv_sec = 0;
    timeout.tv_usec = 500000;
    ::setsockopt(result, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof(timeout));
    ::setsockopt(result, SOL_SOCKET, SO_SNDTIMEO, &timeout, sizeof(timeout));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(m_port);
    if (::inet_pton(AF_INET, m_host.c_str(), &address.sin_addr) != 1
        || ::connect(result, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
        ::close(result);
        return -1;
    }
    return result;
}

void WorkflowBridge::run()
{
    while (m_running.load()) {
        const int socket = connectSocket();
        if (socket < 0) {
            std::unique_lock lock(m_mutex);
            m_wakeup.wait_for(lock, std::chrono::milliseconds(500));
            continue;
        }
        {
            std::lock_guard lock(m_mutex);
            ++m_session;
            m_receiveBuffer.clear();
            m_updates.clear();
            m_reliableUpdateCount = 0;
            m_snapshots.clear();
            m_connected.store(true);
        }

        while (m_running.load() && m_connected.load()) {
            std::string command;
            {
                std::lock_guard lock(m_mutex);
                for (auto it = m_commands.begin(); it != m_commands.end();) {
                    if (it->session < m_session)
                        it = m_commands.erase(it);
                    else
                        ++it;
                }
                const auto current = std::find_if(
                    m_commands.begin(), m_commands.end(), [this](const PendingCommand &entry) {
                        return entry.session == m_session;
                    });
                if (current != m_commands.end()) {
                    command = std::move(current->message);
                    m_commands.erase(current);
                }
            }
            // A failed or partial physical command is ambiguous. Never replay it
            // into a later ROS workflow session; the operator must request it again.
            if (!command.empty() && !writeCommand(socket, command))
                break;

            pollfd descriptor{socket, POLLIN | POLLERR | POLLHUP, 0};
            const int polled = ::poll(&descriptor, 1, command.empty() ? 100 : 0);
            if (polled < 0 && errno != EINTR)
                break;
            if (descriptor.revents & POLLIN)
                readSocket(socket);
            if (descriptor.revents & (POLLERR | POLLHUP))
                break;
        }
        ::close(socket);
        m_connected.store(false);
        {
            std::lock_guard lock(m_mutex);
            for (auto it = m_commands.begin(); it != m_commands.end();) {
                if (it->session <= m_session)
                    it = m_commands.erase(it);
                else
                    ++it;
            }
            m_receiveBuffer.clear();
            m_updates.clear();
            m_reliableUpdateCount = 0;
            m_snapshots.clear();
        }
    }
    m_connected.store(false);
}

void WorkflowBridge::readSocket(int socket)
{
    char buffer[65536];
    const ssize_t received = ::recv(socket, buffer, sizeof(buffer), 0);
    if (received <= 0) {
        m_connected.store(false);
        return;
    }

    std::vector<std::string> lines;
    {
        std::lock_guard lock(m_mutex);
        m_receiveBuffer.append(buffer, static_cast<std::size_t>(received));
        if (m_receiveBuffer.size() > 8 * 1024 * 1024) {
            m_receiveBuffer.clear();
            m_connected.store(false);
            return;
        }
        while (true) {
            const auto newline = m_receiveBuffer.find('\n');
            if (newline == std::string::npos)
                break;
            lines.push_back(m_receiveBuffer.substr(0, newline));
            m_receiveBuffer.erase(0, newline + 1);
        }
    }
    for (auto &line : lines) {
        processLine(std::move(line));
        if (!m_connected.load())
            break;
    }
}

void WorkflowBridge::processLine(std::string line)
{
    std::string type;
    try {
        const auto document = nlohmann::json::parse(line);
        type = document.value("type", "");
    } catch (...) {
        return;
    }
    if (type.rfind("workflow_", 0) != 0)
        return;

    std::lock_guard lock(m_mutex);
    if (type == "workflow_state" || type == "workflow_map"
        || type == "workflow_geometry") {
        m_snapshots[type] = std::move(line);
        // Keep only the newest pending frame of each snapshot type while
        // preserving the order of non-replaceable acknowledgements.
        for (auto it = m_updates.begin(); it != m_updates.end();) {
            if (it->snapshot && it->type == type)
                it = m_updates.erase(it);
            else
                ++it;
        }
        m_updates.push_back({type, {}, true});
        return;
    }
    // Never silently evict an acknowledgement. If a consumer cannot keep up,
    // stop accepting commands and force the control session to reset.
    if (m_reliableUpdateCount >= 64 || line.size() > 65536) {
        m_updates.clear();
        m_reliableUpdateCount = 0;
        m_snapshots.clear();
        m_updateOverflow = true;
        m_connected.store(false);
        return;
    }
    m_updates.push_back({type, std::move(line), false});
    ++m_reliableUpdateCount;
}

bool WorkflowBridge::writeCommand(int socket, const std::string &message)
{
    const std::string framed = message + '\n';
    std::size_t offset = 0;
    while (offset < framed.size()) {
        const ssize_t sent = ::send(socket, framed.data() + offset,
                                    framed.size() - offset, MSG_NOSIGNAL);
        if (sent > 0) {
            offset += static_cast<std::size_t>(sent);
            continue;
        }
        if (errno == EINTR)
            continue;
        return false;
    }
    return true;
}

} // namespace duojin::remote
