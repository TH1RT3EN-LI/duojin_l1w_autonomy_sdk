#include "control_server.h"

#include <nlohmann/json.hpp>

#include <arpa/inet.h>
#include <cerrno>
#include <chrono>
#include <cmath>
#include <cstring>
#include <fcntl.h>
#include <iostream>
#include <limits>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <utility>

namespace duojin::remote {
namespace {

using Json = nlohmann::json;

bool constantTimeEqual(const std::string &left, const std::string &right)
{
    std::size_t difference = left.size() ^ right.size();
    const std::size_t count = std::max(left.size(), right.size());
    for (std::size_t index = 0; index < count; ++index) {
        const unsigned char a = index < left.size() ? left[index] : 0;
        const unsigned char b = index < right.size() ? right[index] : 0;
        difference |= a ^ b;
    }
    return difference == 0;
}

std::uint64_t unsignedValue(const Json &json, const char *name)
{
    if (!json.contains(name) || !json[name].is_number_unsigned())
        return 0;
    return json[name].get<std::uint64_t>();
}

std::string stringValue(const Json &json, const char *name,
                        const std::string &fallback = {})
{
    if (!json.contains(name) || !json[name].is_string())
        return fallback;
    return json[name].get<std::string>();
}

int integerValue(const Json &json, const char *name, int fallback)
{
    if (!json.contains(name) || !json[name].is_number_integer())
        return fallback;
    try {
        return json[name].get<int>();
    } catch (...) {
        return fallback;
    }
}

float floatValue(const Json &json, const char *name)
{
    if (!json.contains(name) || !json[name].is_number())
        return std::numeric_limits<float>::quiet_NaN();
    try {
        return json[name].get<float>();
    } catch (...) {
        return std::numeric_limits<float>::quiet_NaN();
    }
}

} // namespace

ControlServer::ControlServer(CommandArbiter &arbiter, RobotRuntime &runtime,
                             ProgramSupervisor &programs, WorkflowBridge &workflow,
                             ValveRelay &valveRelay, GatewayConfig config)
    : m_arbiter(arbiter), m_runtime(runtime), m_programs(programs),
      m_workflow(workflow), m_valveRelay(valveRelay), m_config(std::move(config))
{
}

ControlServer::~ControlServer()
{
    closeClient();
    if (m_listener >= 0)
        ::close(m_listener);
}

int ControlServer::run()
{
    if (!openListener())
        return 1;

    auto nextTelemetry = std::chrono::steady_clock::now();
    while (m_running.load()) {
        pollfd descriptors[2] = {
            {m_listener, POLLIN, 0},
            {m_client, POLLIN | POLLERR | POLLHUP, 0}
        };
        const int count = m_client >= 0 ? 2 : 1;
        const int result = ::poll(descriptors, count, 25);
        if (result < 0 && errno != EINTR) {
            std::cerr << "poll failed: " << std::strerror(errno) << '\n';
            return 1;
        }
        if (descriptors[0].revents & POLLIN)
            acceptClient();
        if (m_client >= 0 && descriptors[1].fd == m_client) {
            if (descriptors[1].revents & POLLIN)
                readClient();
            if (descriptors[1].revents & (POLLERR | POLLHUP))
                closeClient();
        }
        sendValveResults();

        const auto now = std::chrono::steady_clock::now();
        if (now >= nextTelemetry) {
            if (m_authenticated)
                sendTelemetry();
            sendWorkflowUpdates();
            nextTelemetry = now + std::chrono::milliseconds(100);
        }
    }
    return 0;
}

void ControlServer::stop()
{
    m_running.store(false);
}

bool ControlServer::openListener()
{
    m_listener = ::socket(AF_INET, SOCK_STREAM | SOCK_CLOEXEC, 0);
    if (m_listener < 0)
        return false;

    int reuse = 1;
    ::setsockopt(m_listener, SOL_SOCKET, SO_REUSEADDR, &reuse, sizeof(reuse));

    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(m_config.listenPort);
    if (::inet_pton(AF_INET, m_config.listenAddress.c_str(), &address.sin_addr) != 1) {
        std::cerr << "invalid listen address\n";
        return false;
    }
    if (::bind(m_listener, reinterpret_cast<sockaddr *>(&address), sizeof(address)) != 0) {
        std::cerr << "bind failed: " << std::strerror(errno) << '\n';
        return false;
    }
    if (::listen(m_listener, 4) != 0)
        return false;
    std::cout << "gateway listening on " << m_config.listenAddress << ':'
              << m_config.listenPort << '\n';
    return true;
}

void ControlServer::acceptClient()
{
    const int client = ::accept4(m_listener, nullptr, nullptr, SOCK_CLOEXEC | SOCK_NONBLOCK);
    if (client < 0)
        return;

    closeClient();
    m_client = client;
    m_session = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    m_authenticated = false;
    m_receiveBuffer.clear();
}

void ControlServer::closeClient()
{
    if (m_session != 0)
        m_arbiter.revokeSession(m_session);
    if (m_client >= 0)
        ::close(m_client);
    m_client = -1;
    m_session = 0;
    m_authenticated = false;
    m_receiveBuffer.clear();
}

void ControlServer::readClient()
{
    char buffer[4096];
    while (true) {
        const ssize_t received = ::recv(m_client, buffer, sizeof(buffer), 0);
        if (received > 0) {
            m_receiveBuffer.append(buffer, static_cast<std::size_t>(received));
        } else if (received == 0) {
            closeClient();
            return;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        } else {
            closeClient();
            return;
        }
    }

    if (m_receiveBuffer.size() > 65536) {
        closeClient();
        return;
    }
    while (true) {
        const auto newline = m_receiveBuffer.find('\n');
        if (newline == std::string::npos)
            break;
        const std::string line = m_receiveBuffer.substr(0, newline);
        m_receiveBuffer.erase(0, newline + 1);
        processLine(line);
        if (m_client < 0)
            break;
    }
}

void ControlServer::processLine(const std::string &line)
{
    Json message;
    try {
        message = Json::parse(line);
    } catch (...) {
        sendAck(0, false, "invalid_json");
        return;
    }

    const std::string type = stringValue(message, "type");
    const std::uint64_t sequence = unsignedValue(message, "seq");
    if (!m_authenticated) {
        if (type != "hello" || integerValue(message, "protocol", 0) != 1
            || !constantTimeEqual(stringValue(message, "token"), m_config.token)) {
            sendAck(sequence, false, "authentication_failed");
            closeClient();
            return;
        }
        m_authenticated = m_arbiter.activateSession(m_session);
        Json response = {
            {"type", "hello_ack"},
            {"protocol", 1},
            {"session", m_session},
            {"accepted", m_authenticated},
            {"capabilities", {
                {"protocol_extensions", {"dual_video", "mapping", "navigation", "valve"}},
                {"high_level_actions", {
                    {{"id", "stand_up"}, {"label", "站立"},
                     {"kind", "action"}, {"icon", "stand.png"}},
                    {{"id", "crawl"}, {"label", "匍匐"},
                     {"kind", "action"}, {"icon", "crawl.png"}},
                    {{"id", "lock"}, {"label", "锁定"},
                     {"kind", "action"}, {"icon", "lock.png"}},
                    {{"id", "stay_mode"}, {"label", "原地模式"},
                     {"kind", "action"}, {"icon", "stay.png"}}
                }}
            }}
        };
        sendLine(response.dump());
        if (m_authenticated) {
            for (const auto &snapshot : m_workflow.snapshots())
                sendLine(snapshot);
        }
        return;
    }

    std::string error;
    if (type == "motion") {
        if (!m_programs.manualControlAvailable()) {
            sendAck(sequence, false, "manual_control_unavailable");
            return;
        }
        const auto now = CommandArbiter::Clock::now();
        const int leaseMs = integerValue(message, "lease_ms", 300);
        if (stringValue(message, "mode") != "normal") {
            sendAck(sequence, false, "invalid_mode");
            return;
        }
        MotionTarget target;
        target.session = m_session;
        target.sequence = sequence;
        target.forward = floatValue(message, "forward");
        target.lateral = floatValue(message, "lateral");
        target.yawRate = floatValue(message, "yaw_rate");
        target.receivedAt = now;
        target.expiresAt = now + std::chrono::milliseconds(leaseMs);
        sendAck(sequence, m_arbiter.submitMotion(target, error), error);
        return;
    }

    if (type == "action") {
        const std::string name = stringValue(message, "name");
        if (!m_programs.manualControlAvailable()) {
            if (name != "soft_estop") {
                sendAck(sequence, false, "manual_control_unavailable");
                return;
            }
            const bool accepted = m_programs.stop("navigation", error);
            sendAck(sequence, accepted, error);
            return;
        }
        ActionTarget target;
        target.session = m_session;
        target.sequence = sequence;
        if (name == "stand_up")
            target.action = RobotAction::StandUp;
        else if (name == "crawl")
            target.action = RobotAction::CrawlPosture;
        else if (name == "lock")
            target.action = RobotAction::Lock;
        else if (name == "stay_mode")
            target.action = RobotAction::StayMode;
        else if (name == "soft_estop")
            target.action = RobotAction::SoftEstop;
        else if (name == "clear_estop")
            target.action = RobotAction::ClearEstop;
        else {
            sendAck(sequence, false, "unknown_action");
            return;
        }
        sendAck(sequence, m_arbiter.submitAction(target, error), error);
        return;
    }

    if (type == "heartbeat") {
        sendAck(sequence, true);
        return;
    }
    if (type == "valve") {
        const std::string command = stringValue(message, "command");
        if (command.size() != 1 || (command[0] != 'W' && command[0] != 'S')) {
            sendAck(sequence, false, "invalid_valve_command");
            return;
        }
        if (!m_valveRelay.submitCommand(command[0], m_session, sequence, error))
            sendAck(sequence, false, error);
        return;
    }
    if (type == "program") {
        const std::string id = stringValue(message, "id");
        const std::string operation = stringValue(message, "operation");
        bool accepted = false;
        if (operation == "start")
            accepted = m_programs.start(id, error);
        else if (operation == "stop")
            accepted = m_programs.stop(id, error);
        else
            error = "invalid_program_operation";
        sendAck(sequence, accepted, error);
        return;
    }
    if (type == "workflow") {
        const std::string operation = stringValue(message, "operation");
        bool accepted = false;
        if (operation == "start_mapping") {
            const auto previousWorkflowSession = m_workflow.session();
            accepted = m_programs.start("mapping", error);
            if (accepted) {
                m_pendingMappingSaveRequest.reset();
                Json command = {
                    {"type", "workflow_command"},
                    {"request_id", sequence},
                    {"operation", "mapping_start"}
                };
                accepted = m_workflow.sendCommandAfter(
                    command.dump(), previousWorkflowSession);
                if (!accepted) {
                    std::string stopError;
                    m_programs.stop("mapping", stopError);
                    error = "workflow_command_queue_full";
                }
            }
        } else if (operation == "stop_mapping") {
            accepted = m_programs.stop("mapping", error);
            if (accepted)
                m_pendingMappingSaveRequest.reset();
        } else if (operation == "save_mapping") {
            Json command = {
                {"type", "workflow_command"},
                {"request_id", sequence},
                {"operation", "mapping_save"}
            };
            if (m_pendingMappingSaveRequest.has_value())
                error = "mapping_save_in_progress";
            else if (!m_workflow.connected())
                error = "workflow_bridge_unavailable";
            else {
                accepted = m_workflow.sendCommand(command.dump());
                if (accepted)
                    m_pendingMappingSaveRequest = sequence;
            }
        } else if (operation == "start_navigation") {
            accepted = m_programs.start("navigation", error);
        } else if (operation == "stop_navigation") {
            accepted = m_programs.stop("navigation", error);
        } else if (operation == "navigation_safety") {
            Json command = {
                {"type", "workflow_command"},
                {"request_id", sequence},
                {"operation", "safety_release"},
                {"release", message.value("release", false)}
            };
            if (!m_workflow.connected())
                error = "workflow_bridge_unavailable";
            else
                accepted = m_workflow.sendCommand(command.dump());
        } else if (operation == "navigation_goal") {
            const float x = floatValue(message, "x");
            const float y = floatValue(message, "y");
            const float yaw = floatValue(message, "yaw");
            if (!std::isfinite(x) || !std::isfinite(y) || !std::isfinite(yaw)) {
                error = "invalid_navigation_goal";
            } else {
                Json command = {
                    {"type", "workflow_command"},
                    {"request_id", sequence},
                    {"operation", "navigation_goal"},
                    {"x", x}, {"y", y}, {"yaw", yaw}
                };
                if (!m_workflow.connected())
                    error = "workflow_bridge_unavailable";
                else
                    accepted = m_workflow.sendCommand(command.dump());
            }
        } else if (operation == "navigation_cancel") {
            Json command = {
                {"type", "workflow_command"},
                {"request_id", sequence},
                {"operation", "navigation_cancel"}
            };
            if (!m_workflow.connected())
                error = "workflow_bridge_unavailable";
            else
                accepted = m_workflow.sendCommand(command.dump());
        } else {
            error = "invalid_workflow_operation";
        }
        if (!accepted && error.empty())
            error = "workflow_command_queue_full";
        sendAck(sequence, accepted, error);
        return;
    }
    sendAck(sequence, false, "unknown_message");
}

void ControlServer::sendTelemetry()
{
    const auto snapshot = m_runtime.telemetry();
    Json message = {
        {"type", "telemetry"},
        {"seq", snapshot.sequence},
        {"sdk_connected", snapshot.sdkConnected},
        {"estopped", snapshot.estopped},
        {"battery", snapshot.battery},
        {"control_mode", snapshot.controlMode},
        {"roll", snapshot.roll},
        {"pitch", snapshot.pitch},
        {"yaw", snapshot.yaw},
        {"velocity_x", snapshot.velocityX},
        {"velocity_y", snapshot.velocityY},
        {"velocity_yaw", snapshot.velocityYaw},
        {"joints", snapshot.joints},
        {"command_age_ms", snapshot.commandAgeMs},
        {"motion_mode", snapshot.motionMode},
        {"action_status", snapshot.actionStatus},
        {"workflow_connected", m_workflow.connected()},
        {"error", snapshot.error}
    };
    message["programs"] = Json::array();
    for (const auto &program : m_programs.snapshots()) {
        message["programs"].push_back({
            {"id", program.id},
            {"label", program.label},
            {"description", program.description},
            {"state", program.state},
            {"exclusive_sdk", program.exclusiveSdk},
            {"exit_code", program.exitCode},
            {"error", program.error}
        });
    }
    sendLine(message.dump());
}

void ControlServer::sendWorkflowUpdates()
{
    for (auto message : m_workflow.takeUpdates()) {
        if (m_pendingMappingSaveRequest.has_value()) {
            try {
                auto update = Json::parse(message);
                if (update.value("type", "") == "workflow_ack"
                    && unsignedValue(update, "request_id")
                           == *m_pendingMappingSaveRequest) {
                    m_pendingMappingSaveRequest.reset();
                    if (update.value("accepted", false)) {
                        std::string stopError;
                        if (!m_programs.stop("mapping", stopError)) {
                            update["accepted"] = false;
                            update["reason"] = stopError.empty()
                                ? "program_stop_failed" : stopError;
                            message = update.dump();
                        }
                    }
                }
            } catch (...) {
                // WorkflowBridge already validates message framing. Ignore a
                // malformed update here and forward it only to an active client.
            }
        }
        if (m_authenticated)
            sendLine(message);
    }
}

void ControlServer::sendValveResults()
{
    for (const auto &result : m_valveRelay.takeResults()) {
        if (m_authenticated && result.session == m_session)
            sendAck(result.sequence, result.accepted, result.error);
    }
}

bool ControlServer::sendLine(const std::string &line)
{
    if (m_client < 0)
        return false;
    const std::string framed = line + '\n';
    std::size_t offset = 0;
    while (offset < framed.size()) {
        const ssize_t sent = ::send(m_client, framed.data() + offset,
                                    framed.size() - offset, MSG_NOSIGNAL);
        if (sent > 0) {
            offset += static_cast<std::size_t>(sent);
            continue;
        }
        if (errno == EINTR)
            continue;
        if (errno == EAGAIN || errno == EWOULDBLOCK) {
            pollfd descriptor{m_client, POLLOUT | POLLERR | POLLHUP, 0};
            const int ready = ::poll(&descriptor, 1, 500);
            if (ready > 0 && (descriptor.revents & POLLOUT))
                continue;
        }
        closeClient();
        return false;
    }
    return true;
}

void ControlServer::sendAck(std::uint64_t sequence, bool accepted, const std::string &reason)
{
    Json response = {
        {"type", "ack"},
        {"seq", sequence},
        {"accepted", accepted}
    };
    if (!reason.empty())
        response["reason"] = reason;
    sendLine(response.dump());
}

} // namespace duojin::remote
