#include "battery_box_reader.h"

#include <cerrno>
#include <cmath>
#include <cstdio>
#include <fcntl.h>
#include <poll.h>
#include <sys/stat.h>
#include <termios.h>
#include <unistd.h>
#include <utility>

namespace duojin::remote {
namespace {
using Clock = std::chrono::steady_clock;
constexpr auto kFreshness = std::chrono::seconds(3);
}
BatteryBoxReader::BatteryBoxReader(std::string device) : m_device(std::move(device)) {}
BatteryBoxReader::~BatteryBoxReader() { closeDevice(); }
void BatteryBoxReader::closeDevice() {
    if (m_fd >= 0) ::close(m_fd);
    m_fd = -1;
    m_valid = false;
    m_reason = "disconnected";
    m_d7Known = false;
    m_controlKnown = false;
    m_lowVoltageKnown = false;
    m_buzzerKnown = false;
    m_buzzerHoldKnown = false;
    if (m_pendingId) {
        m_commandResult = CommandResult{m_pendingId, false};
        m_pendingId = 0;
        m_pendingKind = PendingKind::None;
    }
    m_buffer.clear();
    m_discardLine = false;
}
void BatteryBoxReader::poll() {
    const auto now = Clock::now();
    if (m_device.empty()) return;
    if (m_fd < 0) {
        if (now < m_nextOpen) return;
        m_nextOpen = now + std::chrono::seconds(2);
        m_fd = ::open(m_device.c_str(), O_RDWR | O_NOCTTY | O_NONBLOCK | O_CLOEXEC);
        if (m_fd < 0) return;
        termios settings{};
        if (tcgetattr(m_fd, &settings) != 0) { closeDevice(); return; }
        cfmakeraw(&settings);
        cfsetispeed(&settings, B115200);
        cfsetospeed(&settings, B115200);
        settings.c_cflag |= CLOCAL | CREAD;
        if (tcsetattr(m_fd, TCSANOW, &settings) != 0) { closeDevice(); return; }
        m_reason = "waiting_data";
        m_nextDeviceCheck = now;
    }
    if (now >= m_nextDeviceCheck) {
        m_nextDeviceCheck = now + std::chrono::seconds(1);
        struct stat opened{}, current{};
        if (::fstat(m_fd, &opened) != 0 || ::stat(m_device.c_str(), &current) != 0 ||
                opened.st_dev != current.st_dev || opened.st_ino != current.st_ino ||
                opened.st_rdev != current.st_rdev) {
            closeDevice();
            return;
        }
    }
    if (m_pendingId && now >= m_commandDeadline) {
        m_commandResult = CommandResult{m_pendingId, false};
        m_pendingId = 0;
        m_pendingKind = PendingKind::None;
    }
    char bytes[512];
    // Bounded work protects control and STOP handling from serial floods.
    for (int n = 0; n < 4; ++n) {
        const ssize_t count = ::read(m_fd, bytes, sizeof(bytes));
        if (count < 0) {
            if (errno != EAGAIN && errno != EWOULDBLOCK && errno != EINTR) closeDevice();
            break;
        }
        if (count == 0) {
            // Some nonblocking TTYs return zero when idle. Only a confirmed
            // hangup/error is a disconnect; avoid repeatedly reopening USB.
            pollfd descriptor{m_fd, POLLIN, 0};
            if (::poll(&descriptor, 1, 0) < 0 ||
                    (descriptor.revents & (POLLHUP | POLLERR | POLLNVAL)))
                closeDevice();
            break;
        }
        for (ssize_t i = 0; i < count; ++i) {
            if (bytes[i] == '\n') {
                if (!m_discardLine) consume(m_buffer);
                m_buffer.clear();
                m_discardLine = false;
            } else if (!m_discardLine && bytes[i] != '\r') {
                if (m_buffer.size() >= 512) { m_buffer.clear(); m_discardLine = true; }
                else m_buffer.push_back(bytes[i]);
            }
        }
    }
}
void BatteryBoxReader::consume(const std::string &line) {
    if (line == "BUZZER_HOLD_V1") {
        m_buzzerHoldKnown = true;
        m_buzzerHoldTime = Clock::now();
        return;
    }
    if (line == "BUZZER_V1") {
        m_buzzerKnown = true;
        m_buzzerTime = Clock::now();
        return;
    }
    if (line == "D7_CONTROL_V1") {
        m_controlKnown = true;
        m_controlTime = Clock::now();
        return;
    }
    unsigned int latched = 0, sampleValid = 0, storageOk = 0;
    int statusEnd = 0;
    if (std::sscanf(line.c_str(), "LV_ALARM_V1 latched=%u sample_valid=%u storage_ok=%u%n",
                    &latched, &sampleValid, &storageOk, &statusEnd) == 3
            && statusEnd == static_cast<int>(line.size())
            && latched <= 1 && sampleValid <= 1 && storageOk <= 1
            && (storageOk != 0 || latched != 0)) {
        m_lowVoltageKnown = true;
        m_lowVoltageLatched = latched != 0;
        m_lowVoltageSampleValid = sampleValid != 0;
        m_lowVoltageStorageOk = storageOk != 0;
        m_lowVoltageTime = Clock::now();
        return;
    }
    // A malformed or contradictory status must not leave an earlier
    // apparently healthy status available for a reset decision.
    if (line.rfind("LV_ALARM_V1", 0) == 0) {
        m_lowVoltageKnown = false;
        return;
    }
    unsigned int id = 0;
    int buzzerEnd = 0;
    if (m_pendingKind == PendingKind::Buzzer && m_pendingId &&
        ((std::sscanf(line.c_str(), "BUZZER_ACK %u%n", &id, &buzzerEnd) == 1 &&
          buzzerEnd == static_cast<int>(line.size()) && id == m_pendingId) ||
         (buzzerEnd = 0, std::sscanf(line.c_str(), "BUZZER_REJECT %u%n", &id, &buzzerEnd) == 1 &&
          buzzerEnd == static_cast<int>(line.size()) && id == m_pendingId))) {
        m_commandResult = CommandResult{m_pendingId, line.rfind("BUZZER_ACK ", 0) == 0};
        m_pendingId = 0;
        m_pendingKind = PendingKind::None;
        return;
    }
    int resetEnd = 0;
    if (m_pendingKind == PendingKind::LowVoltageReset && m_pendingId &&
        ((std::sscanf(line.c_str(), "LV_RESET_ACK %u%n", &id, &resetEnd) == 1 &&
          resetEnd == static_cast<int>(line.size()) && id == m_pendingId) ||
         (resetEnd = 0, std::sscanf(line.c_str(), "LV_RESET_REJECT %u%n", &id, &resetEnd) == 1 &&
          resetEnd == static_cast<int>(line.size()) && id == m_pendingId))) {
        const bool accepted = line.rfind("LV_RESET_ACK ", 0) == 0;
        m_commandResult = CommandResult{m_pendingId, accepted};
        m_pendingId = 0;
        m_pendingKind = PendingKind::None;
        // The ACK does not replace a fresh status sample.
        m_lowVoltageKnown = false;
        return;
    }
    char level = 0;
    int ackEnd = 0;
    if (std::sscanf(line.c_str(), "D7_ACK %u %c%n", &id, &level, &ackEnd) == 2
            && ackEnd == static_cast<int>(line.size()) && m_pendingKind == PendingKind::D7 && m_pendingId == id
            && (level == 'H' || level == 'L') && (level == 'H') == m_pendingHigh) {
        m_d7Known = true;
        m_d7High = m_pendingHigh;
        m_d7Time = Clock::now();
        m_commandResult = CommandResult{m_pendingId, true};
        m_pendingId = 0;
        m_pendingKind = PendingKind::None;
        return;
    }
    if (line.rfind("D7=HIGH | MOS_assumed=", 0) == 0 || line.rfind("D7=LOW | MOS_assumed=", 0) == 0) {
        m_d7High = line.rfind("D7=HIGH", 0) == 0;
        m_d7Known = true;
        m_d7Time = Clock::now();
        return;
    }
    if (line.rfind("INA238 read failed", 0) == 0 || line.rfind("INA238 not found", 0) == 0 || line.rfind("INA238 ADC mode=", 0) == 0) {
        m_valid = false;
        m_reason = line.rfind("INA238 ADC mode=", 0) == 0 ? "adc_mode" : "sensor_error";
        return;
    }
    double v, shunt, current, power, resistance;
    int end = 0;
    if (std::sscanf(line.c_str(), "bus=%lf V | shunt=%lf mV | current_est=%lf A | power_est=%lf W | Rshunt_assumed=%lf ohm%n",
                    &v, &shunt, &current, &power, &resistance, &end) != 5 || end != static_cast<int>(line.size()) ||
        !std::isfinite(v) || !std::isfinite(shunt) || !std::isfinite(current) || !std::isfinite(power) ||
        !std::isfinite(resistance) || v < 0 || v > 85 || resistance <= 0 || resistance > 1) return;
    m_voltage = v; m_shunt = shunt; m_current = current; m_power = power;
    m_sampleTime = Clock::now();
    m_valid = true;
    m_reason.clear();
}
nlohmann::json BatteryBoxReader::snapshot() const {
    const auto now = Clock::now();
    nlohmann::json result;
    if (m_device.empty()) result = {{"valid", false}, {"reason", "disabled"}};
    else if (m_fd < 0 || !m_valid) result = {{"valid", false}, {"reason", m_reason}};
    else if (now - m_sampleTime > kFreshness) result = {{"valid", false}, {"reason", "stale"}};
    else {
        result = {{"valid", true}, {"voltage_v", m_voltage}, {"shunt_mv", m_shunt},
                  {"current_a", m_current}, {"power_w", m_power}};
        result["d7_control_ready"] = m_controlKnown && now - m_controlTime <= kFreshness
                && m_d7Known && now - m_d7Time <= kFreshness;
        if (m_d7Known && now - m_d7Time <= kFreshness) result["d7_high"] = m_d7High;
    }
    if (m_lowVoltageKnown && now - m_lowVoltageTime <= kFreshness) {
        result["low_voltage_latched"] = m_lowVoltageLatched;
        result["low_voltage_sample_valid"] = m_lowVoltageSampleValid;
        result["low_voltage_storage_ok"] = m_lowVoltageStorageOk;
    }
    result["buzzer_ready"] = m_fd >= 0 && m_buzzerKnown && now - m_buzzerTime <= kFreshness
            && m_lowVoltageKnown && now - m_lowVoltageTime <= kFreshness && !m_lowVoltageLatched;
    result["buzzer_hold_ready"] = result["buzzer_ready"].get<bool>() && m_buzzerHoldKnown
            && now - m_buzzerHoldTime <= kFreshness;
    return result;
}
bool BatteryBoxReader::setD7Level(bool high, std::uint32_t id, std::string &error) {
    const auto state = snapshot();
    if (!state.value("valid", false) || !state.value("d7_control_ready", false)) {
        error = "battery_control_unavailable";
        return false;
    }
    if (!id || m_pendingId || m_commandResult.has_value()) {
        error = "battery_control_busy";
        return false;
    }
    const std::string command = "D7_SET " + std::to_string(id) + (high ? " H\n" : " L\n");
    const ssize_t n = ::write(m_fd, command.data(), command.size());
    if (n != static_cast<ssize_t>(command.size())) {
        error = "battery_serial_write_failed";
        closeDevice();
        return false;
    }
    m_pendingId = id;
    m_pendingKind = PendingKind::D7;
    m_pendingHigh = high;
    m_commandDeadline = Clock::now() + std::chrono::seconds(8);
    return true;
}
bool BatteryBoxReader::resetLowVoltage(std::uint32_t id, std::string &error) {
    const auto state = snapshot();
    if (!state.value("valid", false) || !state.value("low_voltage_latched", false)
        || !state.value("low_voltage_sample_valid", false) || !state.value("low_voltage_storage_ok", false)
        || state.value("voltage_v", 0.0) < 24.5) {
        error = "low_voltage_reset_unavailable";
        return false;
    }
    if (!id || m_pendingId || m_commandResult.has_value()) {
        error = "battery_control_busy";
        return false;
    }
    const std::string command = "LV_RESET " + std::to_string(id) + "\n";
    if (::write(m_fd, command.data(), command.size()) != static_cast<ssize_t>(command.size())) {
        error = "battery_serial_write_failed";
        closeDevice();
        return false;
    }
    m_pendingId = id;
    m_pendingKind = PendingKind::LowVoltageReset;
    m_commandDeadline = Clock::now() + std::chrono::seconds(8);
    return true;
}
bool BatteryBoxReader::setBuzzerHeld(bool held, std::string &error) {
    if (m_fd < 0 || (held && !snapshot().value("buzzer_hold_ready", false))) {
        error = "buzzer_unavailable";
        return false;
    }
    const std::string command = held ? "BUZZER_HOLD\n" : "BUZZER_STOP\n";
    if (::write(m_fd, command.data(), command.size()) != static_cast<ssize_t>(command.size())) {
        error = "battery_serial_write_failed";
        closeDevice();
        return false;
    }
    return true;
}
bool BatteryBoxReader::pulseBuzzer(std::uint32_t id, std::string &error) {
    if (!snapshot().value("buzzer_ready", false)) {
        error = "buzzer_unavailable";
        return false;
    }
    if (!id || m_pendingId || m_commandResult.has_value()) {
        error = "battery_control_busy";
        return false;
    }
    const std::string command = "BUZZER_PULSE " + std::to_string(id) + "\n";
    if (::write(m_fd, command.data(), command.size()) != static_cast<ssize_t>(command.size())) {
        error = "battery_serial_write_failed";
        closeDevice();
        return false;
    }
    m_pendingId = id;
    m_pendingKind = PendingKind::Buzzer;
    m_commandDeadline = Clock::now() + std::chrono::seconds(8);
    return true;
}
std::optional<BatteryBoxReader::CommandResult> BatteryBoxReader::takeCommandResult() {
    auto result = m_commandResult;
    m_commandResult.reset();
    return result;
}
}
