#pragma once

#include <cstdint>
#include <string>

namespace duojin::remote {

struct GatewayConfig {
    std::string listenAddress = "0.0.0.0";
    std::uint16_t listenPort = 46000;
    std::string localIp;
    int localPort = 43988;
    std::string robotIp = "192.168.234.1";
    std::string token;
    std::string programCatalog;
    std::string batterySerialDevice;
    bool mappingNavigationEnabled = false;
    std::string workflowBridgeAddress = "127.0.0.1";
    std::uint16_t workflowBridgePort = 46010;
    std::string valveRelayAddress;
    std::uint16_t valveRelayPort = 46023;
    std::string valveRelayToken;
};

GatewayConfig parseGatewayConfig(int argc, char **argv);
std::string gatewayUsage(const char *program);

} // namespace duojin::remote
