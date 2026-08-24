#pragma once

#include "command_arbiter.h"
#include "gateway_config.h"
#include "robot_runtime.h"
#include "program_supervisor.h"
#include "workflow_bridge.h"
#include "valve_relay.h"

#include <atomic>
#include <cstdint>
#include <optional>
#include <string>

namespace duojin::remote {

class ControlServer final
{
public:
    ControlServer(CommandArbiter &arbiter, RobotRuntime &runtime,
                  ProgramSupervisor &programs, WorkflowBridge &workflow,
                  ValveRelay &valveRelay, GatewayConfig config);
    ~ControlServer();

    int run();
    void stop();

private:
    bool openListener();
    void acceptClient();
    void closeClient();
    void readClient();
    void processLine(const std::string &line);
    void sendTelemetry();
    void sendWorkflowUpdates();
    void sendValveResults();
    bool sendLine(const std::string &line);
    void sendAck(std::uint64_t sequence, bool accepted, const std::string &reason = {});

    CommandArbiter &m_arbiter;
    RobotRuntime &m_runtime;
    ProgramSupervisor &m_programs;
    WorkflowBridge &m_workflow;
    ValveRelay &m_valveRelay;
    GatewayConfig m_config;
    std::atomic<bool> m_running{true};
    int m_listener = -1;
    int m_client = -1;
    std::uint64_t m_session = 0;
    bool m_authenticated = false;
    std::string m_receiveBuffer;
    std::optional<std::uint64_t> m_pendingMappingSaveRequest;
};

} // namespace duojin::remote
