# XIAO ESP32-C6 valve relay firmware

This firmware preserves the existing relay behavior:

- `W` (system state: closed) pulses K1 on `D0`/GPIO0 for 200 ms.
- `S` (system state: open) pulses K2 on `D1`/GPIO1 for 200 ms.
- Both outputs are `LOW` while released and `HIGH` while energized.
- Both relays are released during startup.

The serial protocol is framed so the RK3588 relay can correlate an acknowledgement
with the command that caused it:

```text
SET 42 W
ACK 42 W
```

The acknowledgement is emitted only after the pulse has completed and the relay output
has returned to `RELAY_OFF`. Invalid input produces `ERR <sequence> <reason>`.

The matching RK3588 relay is `scripts/run_l1w_esp32_valve_relay.py`. Its serial ACK
timeout defaults to 1.0 s. The NX gateway's outer UDP timeout is 1.25 s, and the blocking
wait runs only in the named `l1w-valve` worker thread.

Build with Arduino CLI using the pinned sketch profile:

```bash
arduino-cli compile --profile xiao_esp32c6 firmware/xiao_esp32c6_valve_relay
```

Before flashing a deployed controller, stop the RK3588 valve relay process so it releases
the serial device, and make a full flash backup. The stable deployed serial path is set by
`DUOJIN_VALVE_SERIAL_PATH`; do not depend on the transient `/dev/ttyACM*` number.

The standard flash layout for this profile is:

- `0x0000`: bootloader
- `0x8000`: partition table
- `0xE000`: `boot_app0.bin`
- `0x10000`: application

On 2026-08-23, the deployed ESP32-C6FH4 was backed up twice and both 4 MB images matched
before this firmware was written. The recoverable backup remains on the RK3588 under
`/home/firefly/esp32-backups/20260823/`.
