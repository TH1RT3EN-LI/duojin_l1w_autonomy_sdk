#include "valve_relay.h"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <chrono>
#include <cstring>
#include <stdexcept>
#include <sys/socket.h>
#include <thread>
#include <unistd.h>

using namespace std::chrono_literals;

void require(bool condition, const char *message)
{
    if (!condition)
        throw std::runtime_error(message);
}

int main()
{
    const int listener = ::socket(AF_INET, SOCK_DGRAM | SOCK_CLOEXEC, 0);
    if (listener < 0)
        throw std::runtime_error("socket failed");

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    if (::bind(listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0)
        throw std::runtime_error("bind failed");
    socklen_t addressLength = sizeof(address);
    if (::getsockname(listener, reinterpret_cast<sockaddr *>(&address),
                      &addressLength) != 0)
        throw std::runtime_error("getsockname failed");

    std::thread server([listener] {
        char buffer[512];
        sockaddr_in sender{};
        socklen_t senderLength = sizeof(sender);
        const ssize_t received = ::recvfrom(
            listener, buffer, sizeof(buffer), 0,
            reinterpret_cast<sockaddr *>(&sender), &senderLength);
        require(received > 0, "request not received");
        const auto request = nlohmann::json::parse(buffer, buffer + received);
        std::this_thread::sleep_for(80ms);
        const std::string response = nlohmann::json({
            {"seq", request.at("seq")},
            {"accepted", true}
        }).dump();
        const ssize_t sent = ::sendto(
            listener, response.data(), response.size(), 0,
            reinterpret_cast<sockaddr *>(&sender), senderLength);
        require(sent == static_cast<ssize_t>(response.size()), "response not sent");
        ::close(listener);
    });

    duojin::remote::GatewayConfig config;
    config.valveRelayAddress = "127.0.0.1";
    config.valveRelayPort = ntohs(address.sin_port);
    config.valveRelayToken = "test-valve-token-123456";
    duojin::remote::ValveRelay relay(config);

    std::string error;
    const auto started = std::chrono::steady_clock::now();
    require(relay.submitCommand('W', 7, 11, error), "command rejected");
    const auto submitTime = std::chrono::steady_clock::now() - started;
    require(submitTime < 20ms, "submission blocked on relay response");

    std::vector<duojin::remote::ValveRelay::Result> results;
    const auto deadline = std::chrono::steady_clock::now() + 500ms;
    while (results.empty() && std::chrono::steady_clock::now() < deadline) {
        std::this_thread::sleep_for(5ms);
        results = relay.takeResults();
    }
    require(results.size() == 1, "missing relay result");
    require(results.front().session == 7, "wrong result session");
    require(results.front().sequence == 11, "wrong result sequence");
    require(results.front().accepted, "relay result rejected");
    require(results.front().error.empty(), "unexpected relay error");
    server.join();
    return 0;
}
