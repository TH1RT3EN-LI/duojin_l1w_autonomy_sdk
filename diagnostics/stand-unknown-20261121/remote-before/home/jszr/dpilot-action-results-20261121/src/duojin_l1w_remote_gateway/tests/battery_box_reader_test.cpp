#include "battery_box_reader.h"
#include <cassert>
#include <chrono>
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
}
