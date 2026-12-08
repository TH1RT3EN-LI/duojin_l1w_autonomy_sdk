#pragma once

#include "command_arbiter.h"
#include "battery_box_reader.h"
#include "arm_battery_forwarder.h"
#include "gateway_config.h"
#include "robot_runtime.h"
#include "program_supervisor.h"
#include "workflow_bridge.h"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <deque>
#include <optional>
#include <string>

namespace duojin::remote {

class ControlServer final
{
public:
    ControlServer(CommandArbiter &arbiter, RobotRuntime &runtime,
                  ProgramSupervisor &programs, WorkflowBridge &workflow,
                  GatewayConfig config);
    ~ControlServer();

    int run();
    void stop();

private:
    bool openListener();
    void acceptClient();
    void closeClient();
    void closeCandidate();
    void readCandidate();
    void readClient();
    void processLine(const std::string &line);
    void sendTelemetry();
    void sendWorkflowUpdates();
    bool sendLine(const std::string &line);
    void flushOutput();
    void sendAck(std::uint64_t sequence, bool accepted, const std::string &reason = {});

    CommandArbiter &m_arbiter;
    RobotRuntime &m_runtime;
    ProgramSupervisor &m_programs;
    WorkflowBridge &m_workflow;
    GatewayConfig m_config;
    BatteryBoxReader m_batteryBox;
    ArmBatteryForwarder m_armBatteryForwarder;
    std::chrono::steady_clock::time_point m_nextArmBatteryUpdate{};
    std::atomic<bool> m_running{true};
    int m_listener = -1;
    int m_client = -1;
    int m_candidate = -1;
    std::string m_candidateBuffer;
    std::chrono::steady_clock::time_point m_candidateDeadline;
    std::uint64_t m_session = 0;
    bool m_authenticated = false;
    std::string m_receiveBuffer;
    std::deque<std::string> m_sendQueue;
    std::size_t m_sendOffset = 0;
    std::size_t m_pendingBytes = 0;
    std::optional<std::uint64_t> m_pendingMappingSaveRequest;
    struct BatteryRequest { std::uint32_t id; std::uint64_t sequence; std::uint64_t session; };
    std::optional<BatteryRequest> m_pendingBatteryRequest;
    std::uint32_t m_nextBatteryCommandId = 0;
    bool m_buzzerHeld = false;
};

} // namespace duojin::remote
