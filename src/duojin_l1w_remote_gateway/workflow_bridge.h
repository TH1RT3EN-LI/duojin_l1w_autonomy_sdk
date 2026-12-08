#pragma once

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace duojin::remote {

class WorkflowBridge final
{
public:
    WorkflowBridge(std::string host, std::uint16_t port);
    ~WorkflowBridge();

    WorkflowBridge(const WorkflowBridge &) = delete;
    WorkflowBridge &operator=(const WorkflowBridge &) = delete;

    void start();
    void stop();
    bool connected() const { return m_connected.load(); }
    std::uint64_t session() const;
    bool sendCommand(std::string message);
    bool sendCommandAfter(std::string message, std::uint64_t previousSession);
    std::vector<std::string> takeUpdates();
    bool takeUpdateOverflow();
    std::vector<std::string> snapshots() const;

private:
    void run();
    int connectSocket() const;
    void readSocket(int socket);
    void processLine(std::string line);
    bool writeCommand(int socket, const std::string &message);
    bool enqueueCommand(std::string message, std::uint64_t session);

    struct PendingCommand {
        std::string message;
        std::uint64_t session = 0;
    };
    struct PendingUpdate {
        std::string type;
        // Snapshot entries reference m_snapshots; other updates own their frame.
        std::string message;
        bool snapshot = false;
    };

    std::string m_host;
    std::uint16_t m_port;
    std::atomic<bool> m_running{false};
    std::atomic<bool> m_connected{false};
    std::thread m_thread;

    mutable std::mutex m_mutex;
    std::condition_variable m_wakeup;
    std::deque<PendingCommand> m_commands;
    std::deque<PendingUpdate> m_updates;
    std::size_t m_reliableUpdateCount = 0;
    bool m_updateOverflow = false;
    std::map<std::string, std::string> m_snapshots;
    std::string m_receiveBuffer;
    std::uint64_t m_session = 0;
};

} // namespace duojin::remote
