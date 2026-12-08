#include "workflow_bridge.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>
#include <chrono>
#include <functional>
#include <string>
#include <thread>

namespace {
bool waitFor(const std::function<bool()> &predicate)
{
    for (int i = 0; i < 200; ++i) {
        if (predicate()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
    }
    return false;
}
bool sendAll(int fd, const std::string &data)
{
    std::size_t offset = 0;
    while (offset < data.size()) {
        const auto size = ::send(fd, data.data() + offset, data.size() - offset, MSG_NOSIGNAL);
        if (size <= 0) return false;
        offset += static_cast<std::size_t>(size);
    }
    return true;
}
}

int main()
{
    const int listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (listener < 0 || ::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address))
        || ::listen(listener, 1)) return 1;
    socklen_t size = sizeof(address);
    if (::getsockname(listener, reinterpret_cast<sockaddr *>(&address), &size)) return 2;
    duojin::remote::WorkflowBridge bridge("127.0.0.1", ntohs(address.sin_port));
    bridge.start();
    const int peer = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
    if (peer < 0 || !waitFor([&] { return bridge.connected(); })) return 3;
    std::string burst = "{\"type\":\"workflow_ack\",\"request_id\":12,\"accepted\":true}\n";
    for (int i = 0; i < 100; ++i)
        burst += "{\"type\":\"workflow_geometry\",\"index\":" + std::to_string(i) + "}\n";
    if (!sendAll(peer, burst)) return 4;
    const bool received = waitFor([&] {
        const auto snapshots = bridge.snapshots();
        return !snapshots.empty() && snapshots.front().find("\"index\":99") != std::string::npos;
    });
    const auto updates = bridge.takeUpdates();
    bool ack = false;
    int geometries = 0;
    for (const auto &update : updates) {
        if (update.find("workflow_ack") != std::string::npos) ack = true;
        if (update.find("workflow_geometry") != std::string::npos) ++geometries;
    }
    std::string acknowledgements;
    for (int i = 0; i < 65; ++i)
        acknowledgements += "{\"type\":\"workflow_ack\",\"request_id\":"
                            + std::to_string(i) + ",\"accepted\":true}\n";
    const bool sentAcks = sendAll(peer, acknowledgements);
    const bool overflow = waitFor([&] { return bridge.takeUpdateOverflow(); });
    const bool cleared = bridge.takeUpdates().empty();
    bridge.stop();
    ::close(peer);
    ::close(listener);
    return received && ack && geometries == 1 && sentAcks && overflow && cleared ? 0 : 5;
}
