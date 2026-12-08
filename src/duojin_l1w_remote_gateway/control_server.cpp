#include "control_server.h"
#include <cstdlib>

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
constexpr std::size_t kMaxInputFrame = 65536;
constexpr std::size_t kIoBudget = 65536;
// A single compressed map frame may be several megabytes. Bound total queued
// data while allowing normal maps; a stalled client must eventually disconnect.
constexpr std::size_t kMaxPendingOutput = 16 * 1024 * 1024;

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
                             GatewayConfig config)
    : m_arbiter(arbiter), m_runtime(runtime), m_programs(programs),
      m_workflow(workflow), m_config(std::move(config)), m_batteryBox(m_config.batterySerialDevice),
      m_armBatteryForwarder(std::getenv("DPILOT_ARM_POWER_SOCKET") ? std::getenv("DPILOT_ARM_POWER_SOCKET") : "")
{
}

ControlServer::~ControlServer()
{
    closeClient();
    closeCandidate();
    if (m_listener >= 0)
        ::close(m_listener);
}

int ControlServer::run()
{
    if (!openListener())
        return 1;

    auto nextTelemetry = std::chrono::steady_clock::now();
    while (m_running.load()) {
        pollfd descriptors[3] = {
            {m_listener, POLLIN, 0},
            {m_client, static_cast<short>(POLLIN | POLLERR | POLLHUP
                                        | (m_sendQueue.empty() ? 0 : POLLOUT)), 0},
            {m_candidate, POLLIN | POLLERR | POLLHUP, 0}
        };
        const int result = ::poll(descriptors, 3, 25);
        if (result < 0 && errno != EINTR) {
            std::cerr << "poll failed: " << std::strerror(errno) << '\n';
            return 1;
        }
        if (descriptors[0].revents & POLLIN)
            acceptClient();
        if (m_client >= 0 && descriptors[1].fd == m_client) {
            if (descriptors[1].revents & POLLIN)
                readClient();
            if (m_client >= 0 && descriptors[1].fd == m_client
                && descriptors[1].revents & POLLOUT)
                flushOutput();
            if (m_client >= 0 && descriptors[1].fd == m_client
                && descriptors[1].revents & (POLLERR | POLLHUP | POLLNVAL))
                closeClient();
        }
        if (m_candidate >= 0 && descriptors[2].fd == m_candidate) {
            if (descriptors[2].revents & POLLIN)
                readCandidate();
            if (m_candidate >= 0 && descriptors[2].fd == m_candidate
                && (descriptors[2].revents & (POLLERR | POLLHUP | POLLNVAL)))
                closeCandidate();
        }

        m_batteryBox.poll();
        if (std::chrono::steady_clock::now() >= m_nextArmBatteryUpdate) {
            m_armBatteryForwarder.submit(m_batteryBox.snapshot());
            m_nextArmBatteryUpdate = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        }
        if (const auto completed = m_batteryBox.takeCommandResult()) {
            if (m_pendingBatteryRequest && completed->id == m_pendingBatteryRequest->id) {
                if (m_authenticated && m_session == m_pendingBatteryRequest->session)
                    sendAck(m_pendingBatteryRequest->sequence, completed->accepted,
                            completed->accepted ? "" : "battery_control_unconfirmed");
                m_pendingBatteryRequest.reset();
            }
        }
        const auto now = std::chrono::steady_clock::now();
        if (m_candidate >= 0 && now >= m_candidateDeadline)
            closeCandidate();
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

    // Only the pending handshake is replaced; an active session survives until
    // a new client has proved it knows the token.
    closeCandidate();
    m_candidate = client;
    m_candidateBuffer.clear();
    m_candidateDeadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
}

void ControlServer::closeCandidate()
{
    if (m_candidate >= 0)
        ::close(m_candidate);
    m_candidate = -1;
    m_candidateBuffer.clear();
}

void ControlServer::readCandidate()
{
    char buffer[4096];
    for (;;) {
        const ssize_t received = ::recv(m_candidate, buffer, sizeof(buffer), 0);
        if (received > 0)
            m_candidateBuffer.append(buffer, static_cast<std::size_t>(received));
        else if (received == 0) { closeCandidate(); return; }
        else if (errno == EINTR) continue;
        else if (errno == EAGAIN || errno == EWOULDBLOCK) break;
        else { closeCandidate(); return; }
        if (m_candidateBuffer.size() > 65536) { closeCandidate(); return; }
    }
    const auto newline = m_candidateBuffer.find('\n');
    if (newline == std::string::npos)
        return;
    const std::string hello = m_candidateBuffer.substr(0, newline);
    try {
        const Json message = Json::parse(hello);
        if (stringValue(message, "type") != "hello"
            || integerValue(message, "protocol", 0) != 1
            || !constantTimeEqual(stringValue(message, "token"), m_config.token)) {
            closeCandidate();
            return;
        }
    } catch (...) { closeCandidate(); return; }

    std::string remaining = m_candidateBuffer.substr(newline + 1);
    const int accepted = m_candidate;
    m_candidate = -1;
    m_candidateBuffer.clear();
    closeClient();
    m_client = accepted;
    m_session = static_cast<std::uint64_t>(
        std::chrono::steady_clock::now().time_since_epoch().count());
    m_authenticated = false;
    m_receiveBuffer = std::move(remaining);
    processLine(hello);
    if (m_client >= 0 && !m_receiveBuffer.empty())
        readClient();
}

void ControlServer::closeClient()
{
    if (m_buzzerHeld) {
        std::string ignored;
        m_batteryBox.setBuzzerHeld(false, ignored);
        m_buzzerHeld = false;
    }
    if (m_session != 0)
        m_arbiter.revokeSession(m_session);
    if (m_client >= 0)
        ::close(m_client);
    m_client = -1;
    m_session = 0;
    m_authenticated = false;
    m_receiveBuffer.clear();
    m_sendQueue.clear();
    m_sendOffset = 0;
    m_pendingBytes = 0;
}

void ControlServer::readClient()
{
    // Process complete frames as they arrive, and cap both a single frame and
    // work per poll iteration. This prevents a busy peer starving other events.
    const auto processFrames = [this]() {
        for (;;) {
            const auto newline = m_receiveBuffer.find('\n');
            if (newline == std::string::npos)
                return true;
            if (newline > kMaxInputFrame) {
                closeClient();
                return false;
            }
            const std::string line = m_receiveBuffer.substr(0, newline);
            m_receiveBuffer.erase(0, newline + 1);
            processLine(line);
            if (m_client < 0)
                return false;
        }
    };
    if (!processFrames())
        return;
    char buffer[4096];
    std::size_t bytesRead = 0;
    while (bytesRead < kIoBudget) {
        const ssize_t received = ::recv(m_client, buffer,
                                        std::min(sizeof(buffer), kIoBudget - bytesRead), 0);
        if (received > 0) {
            m_receiveBuffer.append(buffer, static_cast<std::size_t>(received));
            bytesRead += static_cast<std::size_t>(received);
            if (!processFrames())
                return;
            if (m_receiveBuffer.size() > kMaxInputFrame) {
                closeClient();
                return;
            }
        } else if (received == 0) {
            closeClient();
            return;
        } else if (errno == EAGAIN || errno == EWOULDBLOCK) {
            break;
        } else if (errno != EINTR) {
            closeClient();
            return;
        }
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
                {"protocol_extensions", m_config.mappingNavigationEnabled
                    ? Json::array({"dual_video", "mapping", "navigation", "action_results"})
                    : Json::array({"dual_video", "action_results"})},
                {"high_level_actions", {
                    {{"id", "stand_up"}, {"label", "站立"},
                     {"kind", "action"}, {"icon", "stand.png"}},
                    {{"id", "lie_down"}, {"label", "趴下"},
                     {"kind", "action"}, {"icon", "crawl.png"}},
                    {{"id", "crawl"}, {"label", "匍匐行走"},
                     {"kind", "action"}, {"icon", "crawl.png"}}
                }}
            }}
        };
        response["capabilities"]["protocol_extensions"].push_back("motion_limits_v2");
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
        const std::string mode = stringValue(message, "mode");
        if (mode != "normal" && mode != "crawl" && mode != "climb") {
            sendAck(sequence, false, "invalid_mode");
            return;
        }
        MotionTarget target;
        target.session = m_session;
        target.sequence = sequence;
        target.mode = mode == "crawl" ? MotionMode::Crawl
            : mode == "climb" ? MotionMode::Climb : MotionMode::Normal;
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
        else if (name == "lie_down")
            target.action = RobotAction::LieDown;
        else if (name == "crawl")
            target.action = RobotAction::CrawlPosture;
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
    if (type == "battery_buzzer_hold") {
        if (sequence == 0 || !message.contains("held") || !message["held"].is_boolean()) {
            sendAck(sequence, false, "invalid_battery_command");
            return;
        }
        const bool held = message["held"].get<bool>();
        const bool accepted = m_batteryBox.setBuzzerHeld(held, error);
        m_buzzerHeld = held && accepted;
        if (!accepted) sendAck(sequence, false, error);
        return;
    }
    if (type == "battery_buzzer") {
        if (sequence == 0) { sendAck(sequence, false, "invalid_battery_command"); return; }
        if (m_pendingBatteryRequest) { sendAck(sequence, false, "battery_control_busy"); return; }
        if (++m_nextBatteryCommandId == 0) ++m_nextBatteryCommandId;
        if (!m_batteryBox.pulseBuzzer(m_nextBatteryCommandId, error))
            sendAck(sequence, false, error);
        else
            m_pendingBatteryRequest = BatteryRequest{m_nextBatteryCommandId, sequence, m_session};
        return;
    }
    if (type == "battery_low_voltage_reset") {
        if (sequence == 0) { sendAck(sequence, false, "invalid_battery_command"); return; }
        if (m_pendingBatteryRequest) { sendAck(sequence, false, "battery_control_busy"); return; }
        if (++m_nextBatteryCommandId == 0) ++m_nextBatteryCommandId;
        if (!m_batteryBox.resetLowVoltage(m_nextBatteryCommandId, error))
            sendAck(sequence, false, error);
        else
            m_pendingBatteryRequest = BatteryRequest{m_nextBatteryCommandId, sequence, m_session};
        return;
    }
    if (type == "battery_d7") {
        if (sequence == 0 || !message.contains("high") || !message["high"].is_boolean()) {
            sendAck(sequence, false, "invalid_battery_command");
            return;
        }
        if (m_pendingBatteryRequest) {
            sendAck(sequence, false, "battery_control_busy");
            return;
        }
        if (++m_nextBatteryCommandId == 0)
            ++m_nextBatteryCommandId;
        if (!m_batteryBox.setD7Level(message["high"].get<bool>(), m_nextBatteryCommandId, error))
            sendAck(sequence, false, error);
        else
            m_pendingBatteryRequest = BatteryRequest{m_nextBatteryCommandId, sequence, m_session};
        return;
    }
    if (type == "valve") {
        sendAck(sequence, false, "valve_disabled");
        return;
    }
    if (type == "program") {
        const std::string id = stringValue(message, "id");
        const std::string operation = stringValue(message, "operation");
        bool accepted = false;
        if (operation == "start" && !m_config.mappingNavigationEnabled
            && (id == "mapping" || id == "navigation"))
            error = "feature_disabled";
        else if (operation == "start")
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
        const bool releaseNavigation = operation == "navigation_safety"
            && message.contains("release") && message["release"].is_boolean()
            && message["release"].get<bool>();
        if (!m_config.mappingNavigationEnabled && (operation == "start_mapping" || operation == "start_navigation" || operation == "navigation_goal" || releaseNavigation)) {
            sendAck(sequence, false, "feature_disabled");
            return;
        }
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
            if (!message.contains("release") || !message["release"].is_boolean()) {
                sendAck(sequence, false, "invalid_navigation_safety");
                return;
            }
            Json command = {
                {"type", "workflow_command"},
                {"request_id", sequence},
                {"operation", "safety_release"},
                {"release", message["release"]}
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
        // Read the arbiter at transmission time. The runtime snapshot is polled
        // asynchronously and can predate an action ACK, even when this frame
        // is sent after that ACK on the control connection.
        {"estopped", m_arbiter.estopped()},
        {"estop_state_current", true},
        {"battery", snapshot.battery},
        {"battery_box", m_batteryBox.snapshot()},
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
        {"crawl_session_active", snapshot.sdkConnected && snapshot.crawlSession != 0
             && snapshot.crawlSession == m_session && !m_arbiter.estopped()},
        {"lie_down_active", snapshot.sdkConnected && snapshot.lieDownActive && !m_arbiter.estopped()},
        {"action_status", snapshot.actionStatus},
        {"workflow_connected", m_workflow.connected()},
        {"error", snapshot.error}
    };
    if (snapshot.actionResultSession == m_session && snapshot.actionResultSequence != 0) {
        message["action_result_seq"] = snapshot.actionResultSequence;
        message["action_result_accepted"] = snapshot.actionResultAccepted;
    }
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
    if (m_workflow.takeUpdateOverflow()) {
        // Completion is unknown once an acknowledgement is lost. Force the
        // operator session to reconnect rather than presenting false success.
        m_pendingMappingSaveRequest.reset();
        closeClient();
        return;
    }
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

bool ControlServer::sendLine(const std::string &line)
{
    if (m_client < 0)
        return false;
    if (line.size() >= kMaxPendingOutput || m_pendingBytes > kMaxPendingOutput - line.size() - 1) {
        closeClient();
        return false;
    }
    m_sendQueue.push_back(line + '\n');
    m_pendingBytes += line.size() + 1;
    return true;
}

void ControlServer::flushOutput()
{
    std::size_t written = 0;
    while (m_client >= 0 && !m_sendQueue.empty() && written < kIoBudget) {
        const auto &frame = m_sendQueue.front();
        const std::size_t count = std::min(frame.size() - m_sendOffset, kIoBudget - written);
        const ssize_t sent = ::send(m_client, frame.data() + m_sendOffset, count, MSG_NOSIGNAL);
        if (sent > 0) {
            const auto size = static_cast<std::size_t>(sent);
            m_sendOffset += size;
            m_pendingBytes -= size;
            written += size;
            if (m_sendOffset == frame.size()) {
                m_sendQueue.pop_front();
                m_sendOffset = 0;
            }
            continue;
        }
        if (errno == EINTR)
            continue;
        if (sent < 0 && (errno == EAGAIN || errno == EWOULDBLOCK))
            return;
        closeClient();
        return;
    }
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
