#include "arm_battery_forwarder.h"
#include <nlohmann/json.hpp>
#include <sys/socket.h>
#include <sys/un.h>
#include <poll.h>
#include <unistd.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>

using namespace duojin::remote;
static void require(bool ok, const char *why) { if (!ok) throw std::runtime_error(why); }
int main() {
    char dir[] = "/tmp/arm-battery-test-XXXXXX";
    require(mkdtemp(dir) != nullptr, "mkdtemp");
    const std::string path = std::string(dir) + "/arm.sock";
    const int fd = socket(AF_UNIX, SOCK_STREAM, 0);
    require(fd >= 0, "socket");
    sockaddr_un address{}; address.sun_family = AF_UNIX;
    std::memcpy(address.sun_path, path.c_str(), path.size() + 1);
    require(bind(fd, reinterpret_cast<sockaddr *>(&address), sizeof(address)) == 0, "bind");
    require(listen(fd, 4) == 0, "listen");
    {
        ArmBatteryForwarder forwarder(path);
        forwarder.submit({{"valid", true}, {"voltage_v", 24.4}, {"low_voltage_latched", true},
                          {"low_voltage_sample_valid", true}, {"low_voltage_storage_ok", true}});
        pollfd ready{fd, POLLIN, 0}; require(poll(&ready, 1, 2000) == 1, "timeout");
        const int conn = accept(fd, nullptr, nullptr); require(conn >= 0, "accept");
        char buf[2048]; const auto n = read(conn, buf, sizeof(buf));
        require(n > 0, "read"); close(conn);
        const auto message = nlohmann::json::parse(std::string(buf, n));
        require(message.at("cmd") == "battery_guard_update", "command");
        require(message.at("args").at("low_voltage_latched") == true, "latched");
        require(message.at("args").at("voltage_v") == 24.4, "voltage");
    }
    close(fd); unlink(path.c_str()); rmdir(dir);
    std::cout << "battery status forwarded asynchronously\n";
}
