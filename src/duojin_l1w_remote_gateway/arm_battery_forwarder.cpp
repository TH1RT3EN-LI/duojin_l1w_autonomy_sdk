#include "arm_battery_forwarder.h"

#include <cerrno>
#include <cstring>
#include <poll.h>
#include <sys/socket.h>
#include <sys/un.h>
#include <unistd.h>

namespace duojin::remote {
ArmBatteryForwarder::ArmBatteryForwarder(std::string path) : m_path(std::move(path)) {
    if (!m_path.empty()) m_worker = std::thread(&ArmBatteryForwarder::run, this);
}
ArmBatteryForwarder::~ArmBatteryForwarder() {
    { std::lock_guard<std::mutex> lock(m_mutex); m_stopping = true; }
    m_changed.notify_all();
    if (m_worker.joinable()) m_worker.join();
}
void ArmBatteryForwarder::submit(nlohmann::json snapshot) {
    if (m_path.empty()) return;
    { std::lock_guard<std::mutex> lock(m_mutex); m_latest = std::move(snapshot); m_updated = std::chrono::steady_clock::now(); }
    m_changed.notify_one();
}
void ArmBatteryForwarder::run() {
    std::unique_lock<std::mutex> lock(m_mutex);
    while (!m_stopping) {
        m_changed.wait_for(lock, std::chrono::milliseconds(500), [this] { return m_stopping; });
        if (m_stopping) break;
        auto snapshot = m_latest;
        if (std::chrono::steady_clock::now() - m_updated > std::chrono::seconds(2))
            snapshot = {{"valid", false}};
        lock.unlock();
        send(snapshot);
        lock.lock();
    }
}
void ArmBatteryForwarder::send(const nlohmann::json &snapshot) {
    if (m_path.size() >= sizeof(sockaddr_un::sun_path)) return;
    const int fd = ::socket(AF_UNIX, SOCK_STREAM | SOCK_CLOEXEC | SOCK_NONBLOCK, 0);
    if (fd < 0) return;
    sockaddr_un address{}; address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, m_path.c_str(), m_path.size() + 1);
    int result = ::connect(fd, reinterpret_cast<const sockaddr *>(&address), sizeof(address));
    if (result < 0 && errno == EINPROGRESS) {
        pollfd pfd{fd, POLLOUT, 0};
        if (::poll(&pfd, 1, 200) > 0) {
            int error = 0; socklen_t len = sizeof(error);
            result = ::getsockopt(fd, SOL_SOCKET, SO_ERROR, &error, &len) == 0 && error == 0 ? 0 : -1;
        }
    }
    if (result == 0) {
        const auto data = nlohmann::json{{"cmd", "battery_guard_update"}, {"args", snapshot}}.dump() + "\n";
        // Partial or failed snapshots are discarded, never retried or queued.
        (void)::send(fd, data.data(), data.size(), MSG_NOSIGNAL);
    }
    ::close(fd);
}
}
