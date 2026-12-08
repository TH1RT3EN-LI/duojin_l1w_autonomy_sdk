#include "battery_box_reader.h"
#include <cassert>
#include <chrono>
#include <cerrno>
#include <cstdlib>
#include <fcntl.h>
#include <string>
#include <thread>
#include <unistd.h>

using duojin::remote::BatteryBoxReader;
int main() {
    const int master = posix_openpt(O_RDWR | O_NOCTTY);
    assert(master >= 0 && grantpt(master) == 0 && unlockpt(master) == 0);
    BatteryBoxReader reader(ptsname(master));
    reader.poll();
    assert(!reader.snapshot().at("valid"));
    assert(reader.snapshot().at("reason") == "waiting_data");
    auto send = [&](const std::string &s) {
        assert(write(master, s.data(), s.size()) == static_cast<ssize_t>(s.size()));
        std::this_thread::sleep_for(std::chrono::milliseconds(10));
        reader.poll();
    };
    send("D7=HIGH | MOS_assumed=ON (unverified, input only)\n"
         "bus=24.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=24.0000 W | Rshunt_assumed=0.015 ohm\n");
    auto sample = reader.snapshot();
    assert(sample.at("valid") && sample.at("voltage_v") == 24.0 && sample.at("current_a") == 1.0 && sample.at("d7_high"));
    std::string error;
    assert(!sample.at("d7_control_ready"));
    assert(!reader.setD7Level(false, 1, error) && error == "battery_control_unavailable");
    send("D7_CONTROL_V1\nD7=HIGH | MOS_assumed=ON (unverified, input only)\n");
    assert(reader.snapshot().at("d7_control_ready"));
    assert(reader.setD7Level(false, 1, error));
    char command[64]{};
    const auto n = read(master, command, sizeof(command));
    assert(n > 0 && std::string(command, n) == "D7_SET 1 L\n");
    assert(!reader.setD7Level(true, 2, error) && error == "battery_control_busy");
    send("D7_ACK 2 L\nD7_ACK 1 H\n");
    assert(!reader.takeCommandResult().has_value());
    send("D7_ACK 1 L\n");
    auto ack = reader.takeCommandResult();
    assert(ack && ack->id == 1 && ack->accepted && !reader.snapshot().at("d7_high"));
    send("LV_ALARM_V1 latched=1 sample_valid=1 storage_ok=1\n");
    assert(reader.snapshot().at("low_voltage_latched"));
    send("LV_ALARM_V1 latched=0 sample_valid=1 storage_ok=0\n");
    assert(!reader.snapshot().contains("low_voltage_latched"));
    send("LV_ALARM_V1 latched=1 sample_valid=1 storage_ok=1\n");
    send("LV_ALARM_V1 latched=2 sample_valid=1 storage_ok=1\n");
    assert(!reader.snapshot().contains("low_voltage_latched"));
    send("LV_ALARM_V1 latched=1 sample_valid=1 storage_ok=1\n");
    assert(!reader.resetLowVoltage(3, error) && error == "low_voltage_reset_unavailable");
    send("bus=25.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=25.0000 W | Rshunt_assumed=0.015 ohm\n");
    assert(reader.resetLowVoltage(3, error));
    char resetCommand[64]{};
    const auto nreset = read(master, resetCommand, sizeof(resetCommand));
    assert(nreset > 0 && std::string(resetCommand, nreset) == "LV_RESET 3\n");
    send("D7_ACK 3 L\nLV_RESET_ACK 4\n");
    assert(!reader.takeCommandResult().has_value());
    send("LV_RESET_ACK 3\n");
    auto resetAck = reader.takeCommandResult();
    assert(resetAck && resetAck->id == 3 && resetAck->accepted);
    assert(!reader.snapshot().contains("low_voltage_latched"));
    send("LV_ALARM_V1 latched=0 sample_valid=1 storage_ok=1\n");
    assert(reader.snapshot().at("low_voltage_latched") == false);
    assert(!reader.snapshot().at("buzzer_ready"));
    send("BUZZER_V1\n");
    assert(reader.snapshot().at("buzzer_ready"));
    assert(!reader.snapshot().at("buzzer_hold_ready"));
    send("BUZZER_HOLD_V1\n");
    assert(reader.snapshot().at("buzzer_hold_ready"));
    assert(reader.setBuzzerHeld(true, error));
    char holdCommand[64]{};
    const auto nhold = read(master, holdCommand, sizeof(holdCommand));
    assert(nhold > 0 && std::string(holdCommand, nhold) == "BUZZER_HOLD\n");
    assert(reader.setBuzzerHeld(false, error));
    const auto nstop = read(master, holdCommand, sizeof(holdCommand));
    assert(nstop > 0 && std::string(holdCommand, nstop) == "BUZZER_STOP\n");
    assert(reader.pulseBuzzer(4, error));
    char pulseCommand[64]{};
    const auto npulse = read(master, pulseCommand, sizeof(pulseCommand));
    assert(npulse > 0 && std::string(pulseCommand, npulse) == "BUZZER_PULSE 4\n");
    assert(!reader.pulseBuzzer(5, error) && error == "battery_control_busy");
    send("BUZZER_ACK 5\nD7_ACK 4 L\n");
    assert(!reader.takeCommandResult().has_value());
    send("BUZZER_ACK 4\n");
    auto pulseAck = reader.takeCommandResult();
    assert(pulseAck && pulseAck->id == 4 && pulseAck->accepted);
    send("LV_ALARM_V1 latched=1 sample_valid=1 storage_ok=1\n");
    assert(!reader.snapshot().at("buzzer_ready"));
    assert(!reader.snapshot().at("buzzer_hold_ready"));
    assert(!reader.setBuzzerHeld(true, error));
    assert(!reader.pulseBuzzer(6, error) && error == "buzzer_unavailable");
    send("INA238 ADC mode=0x0: stale\n");
    assert(!reader.snapshot().at("valid") && reader.snapshot().at("reason") == "adc_mode");
    send("bus=nan V | shunt=15.000 mV | current_est=1.0000 A | power_est=24.0000 W | Rshunt_assumed=0.015 ohm\n");
    assert(!reader.snapshot().at("valid"));
    send("bus=23.5000 V | shunt=-15.000 mV | current_est=-1.0000 A | power_est=-23.5000 W | Rshunt_assumed=0.015 ohm\n");
    assert(reader.snapshot().at("valid") && reader.snapshot().at("current_a") == -1.0);
    std::this_thread::sleep_for(std::chrono::milliseconds(3100));
    assert(!reader.snapshot().at("valid") && reader.snapshot().at("reason") == "stale");
    send("bus=24.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=24.0000 W | Rshunt_assumed=0.015 ohm\n");
    assert(reader.snapshot().at("valid") && !reader.snapshot().contains("d7_high"));
    close(master);
    reader.poll();
    assert(!reader.snapshot().at("valid"));

    // A stable by-id link may be recreated for a newly enumerated TTY. The
    // previous descriptor can still exist; the reader must follow the link
    // and never emit an unsolicited power command during reconnection.
    char tmp[] = "/tmp/dpilot-battery-reconnect-XXXXXX";
    assert(mkdtemp(tmp));
    const std::string link = std::string(tmp) + "/battery";
    const int first = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    const int second = posix_openpt(O_RDWR | O_NOCTTY | O_NONBLOCK);
    assert(first >= 0 && second >= 0);
    assert(grantpt(first) == 0 && unlockpt(first) == 0);
    assert(grantpt(second) == 0 && unlockpt(second) == 0);
    assert(symlink(ptsname(first), link.c_str()) == 0);
    BatteryBoxReader reconnecting(link);
    reconnecting.poll();
    assert(reconnecting.snapshot().at("reason") == "waiting_data");
    const std::string measurement = "bus=24.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=24.0000 W | Rshunt_assumed=0.015 ohm\n";
    assert(write(first, measurement.data(), measurement.size()) == static_cast<ssize_t>(measurement.size()));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    reconnecting.poll();
    assert(reconnecting.snapshot().at("valid"));
    const std::string replacement = link + ".new";
    assert(symlink(ptsname(second), replacement.c_str()) == 0);
    assert(rename(replacement.c_str(), link.c_str()) == 0);
    std::this_thread::sleep_for(std::chrono::milliseconds(1100));
    reconnecting.poll();
    assert(!reconnecting.snapshot().at("valid"));
    std::this_thread::sleep_for(std::chrono::milliseconds(1000));
    reconnecting.poll();
    assert(reconnecting.snapshot().at("reason") == "waiting_data");
    assert(write(second, measurement.data(), measurement.size()) == static_cast<ssize_t>(measurement.size()));
    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    reconnecting.poll();
    assert(reconnecting.snapshot().at("valid"));
    char unexpected[32];
    assert(read(first, unexpected, sizeof unexpected) == -1 && (errno == EAGAIN || errno == EIO));
    assert(read(second, unexpected, sizeof unexpected) == -1 && errno == EAGAIN);
    close(first);
    close(second);
    unlink(link.c_str());
    rmdir(tmp);
}
