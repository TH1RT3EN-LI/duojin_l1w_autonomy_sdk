#include "gateway_config.h"

#include <cstdlib>
#include <stdexcept>

namespace duojin::remote {
namespace {

std::string environmentValue(const char *name)
{
    const char *value = std::getenv(name);
    return value ? value : "";
}

int parsePort(const std::string &value, const char *name)
{
    std::size_t consumed = 0;
    const int port = std::stoi(value, &consumed);
    if (consumed != value.size() || port < 1 || port > 65535)
        throw std::runtime_error(std::string("invalid ") + name);
    return port;
}

} // namespace

GatewayConfig parseGatewayConfig(int argc, char **argv)
{
    GatewayConfig config;
    config.token = environmentValue("DUOJIN_REMOTE_TOKEN");
    config.localIp = environmentValue("DUOJIN_SDK_LOCAL_IP");
    config.programCatalog = environmentValue("DUOJIN_PROGRAM_CATALOG");
    config.batterySerialDevice = environmentValue("DUOJIN_BATTERY_SERIAL_DEVICE");
    config.mappingNavigationEnabled = environmentValue("DUOJIN_ENABLE_MAPPING_NAVIGATION") == "1";
    config.valveRelayAddress = environmentValue("DUOJIN_VALVE_RELAY_ADDRESS");
    config.valveRelayToken = environmentValue("DUOJIN_VALVE_RELAY_TOKEN");
    const std::string configuredValveRelayPort = environmentValue(
        "DUOJIN_VALVE_RELAY_PORT");
    if (!configuredValveRelayPort.empty())
        config.valveRelayPort = static_cast<std::uint16_t>(
            parsePort(configuredValveRelayPort, "valve relay port"));
    const std::string configuredRobotIp = environmentValue("DUOJIN_ROBOT_IP");
    if (!configuredRobotIp.empty())
        config.robotIp = configuredRobotIp;

    for (int index = 1; index < argc; ++index) {
        const std::string argument = argv[index];
        if (argument == "--help")
            throw std::runtime_error("help");
        if (index + 1 >= argc)
            throw std::runtime_error("missing value for " + argument);
        const std::string value = argv[++index];
        if (argument == "--listen-address")
            config.listenAddress = value;
        else if (argument == "--listen-port")
            config.listenPort = static_cast<std::uint16_t>(parsePort(value, "listen port"));
        else if (argument == "--local-ip")
            config.localIp = value;
        else if (argument == "--local-port")
            config.localPort = parsePort(value, "local port");
        else if (argument == "--robot-ip")
            config.robotIp = value;
        else if (argument == "--token")
            config.token = value;
        else if (argument == "--battery-serial-device")
            config.batterySerialDevice = value;
        else if (argument == "--program-catalog")
            config.programCatalog = value;
        else if (argument == "--workflow-bridge-address")
            config.workflowBridgeAddress = value;
        else if (argument == "--workflow-bridge-port")
            config.workflowBridgePort = static_cast<std::uint16_t>(
                parsePort(value, "workflow bridge port"));
        else if (argument == "--valve-relay-address")
            config.valveRelayAddress = value;
        else if (argument == "--valve-relay-port")
            config.valveRelayPort = static_cast<std::uint16_t>(
                parsePort(value, "valve relay port"));
        else if (argument == "--valve-relay-token")
            config.valveRelayToken = value;
        else
            throw std::runtime_error("unknown option: " + argument);
    }

    if (config.localIp.empty())
        throw std::runtime_error("--local-ip or DUOJIN_SDK_LOCAL_IP is required");
    if (config.token.size() < 16)
        throw std::runtime_error("remote token must contain at least 16 characters");
    if (config.valveRelayAddress.empty())
        config.valveRelayAddress = config.robotIp;
    if (config.valveRelayToken.empty())
        config.valveRelayToken = config.token;
    return config;
}

std::string gatewayUsage(const char *program)
{
    return std::string("Usage: ") + program
        + " --local-ip <dog-ip> [--local-port 43988] [--robot-ip 192.168.234.1]"
          " [--listen-address 0.0.0.0] [--listen-port 46000] [--token <secret>]"
          " [--battery-serial-device <tty>] [--program-catalog <json>] [--workflow-bridge-address 127.0.0.1]"
          " [--workflow-bridge-port 46010] [--valve-relay-address <rk3588-ip>]"
          " [--valve-relay-port 46023] [--valve-relay-token <secret>]";
}

} // namespace duojin::remote
