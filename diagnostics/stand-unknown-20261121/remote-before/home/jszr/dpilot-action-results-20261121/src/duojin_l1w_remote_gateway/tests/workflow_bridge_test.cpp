#include "workflow_bridge.h"

#include <arpa/inet.h>
#include <sys/socket.h>
#include <unistd.h>

#include <atomic>
#include <chrono>
#include <cstring>
#include <functional>
#include <iostream>
#include <poll.h>
#include <string>
#include <thread>

namespace {

bool waitFor(const std::function<bool()> &predicate)
{
    for (int attempt = 0; attempt < 100; ++attempt) {
        if (predicate())
            return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
    return false;
}

} // namespace

int main()
{
    const int listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (listener < 0)
        return 1;
    int reuse = 1;
    ::setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    address.sin_port = 0;
    if (::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0
        || ::listen(listener, 1) != 0) {
        return 2;
    }
    socklen_t addressSize = sizeof(address);
    if (::getsockname(listener, reinterpret_cast<sockaddr *>(&address), &addressSize) != 0)
        return 3;

    std::atomic<bool> bootstrapReceived{false};
    std::atomic<bool> commandReceived{false};
    std::atomic<bool> closeFirst{false};
    std::atomic<bool> secondConnected{false};
    std::atomic<bool> closeSecond{false};
    std::thread server([&] {
        const int client = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
        if (client < 0)
            return;
        const std::string state =
            R"({"type":"workflow_state","mode":"mapping","cloud_age_ms":10})" "\n";
        ::send(client, state.data(), state.size(), MSG_NOSIGNAL);
        std::string receivedCommands;
        while (!closeFirst.load()) {
            pollfd descriptor{client, POLLIN, 0};
            if (::poll(&descriptor, 1, 20) > 0 && (descriptor.revents & POLLIN)) {
                char buffer[1024]{};
                const ssize_t received = ::recv(client, buffer, sizeof(buffer), 0);
                if (received <= 0)
                    break;
                receivedCommands.append(buffer, static_cast<std::size_t>(received));
                bootstrapReceived.store(receivedCommands.find("mapping_start")
                                        != std::string::npos);
                commandReceived.store(receivedCommands.find("mapping_save")
                                      != std::string::npos);
            }
        }
        ::close(client);

        const int second = ::accept4(listener, nullptr, nullptr, SOCK_CLOEXEC);
        if (second < 0)
            return;
        secondConnected.store(true);
        while (!closeSecond.load())
            std::this_thread::sleep_for(std::chrono::milliseconds(10));
        ::close(second);
    });

    duojin::remote::WorkflowBridge bridge(
        "127.0.0.1", ntohs(address.sin_port));
    if (bridge.sendCommand(
            R"({"type":"workflow_command","request_id":0,"operation":"mapping_save"})")) {
        return 4;
    }
    const auto previousSession = bridge.session();
    if (!bridge.sendCommandAfter(
            R"({"type":"workflow_command","request_id":1,"operation":"mapping_start"})",
            previousSession)) {
        return 5;
    }
    bridge.start();
    if (!waitFor([&] { return bridge.connected(); }))
        return 6;
    if (!waitFor([&] { return bootstrapReceived.load(); }))
        return 7;
    if (!bridge.sendCommand(
            R"({"type":"workflow_command","request_id":2,"operation":"mapping_save"})")) {
        return 8;
    }
    if (!waitFor([&] { return commandReceived.load(); }))
        return 9;
    if (!waitFor([&] { return !bridge.takeUpdates().empty(); }))
        return 10;
    const auto snapshots = bridge.snapshots();
    if (snapshots.size() != 1 || snapshots.front().find("workflow_state") == std::string::npos)
        return 11;

    closeFirst.store(true);
    if (!waitFor([&] { return secondConnected.load(); }))
        return 12;
    if (!waitFor([&] { return bridge.snapshots().empty(); }))
        return 13;

    bridge.stop();
    closeSecond.store(true);
    server.join();
    ::close(listener);
    return 0;
}
