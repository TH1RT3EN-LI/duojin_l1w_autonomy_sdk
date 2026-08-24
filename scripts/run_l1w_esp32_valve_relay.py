#!/usr/bin/env python3

import hmac
import json
import os
import select
import socket
import termios
import time


def required_environment(name: str) -> str:
    value = os.environ.get(name, "")
    if not value:
        raise SystemExit(f"missing required environment variable: {name}")
    return value


def parse_port(name: str, default: int) -> int:
    value = int(os.environ.get(name, str(default)))
    if value < 1 or value > 65535:
        raise SystemExit(f"invalid port in {name}")
    return value


def parse_positive_float(name: str, default: float) -> float:
    value = float(os.environ.get(name, str(default)))
    if value <= 0:
        raise SystemExit(f"invalid duration in {name}")
    return value


def open_serial(path: str, baud: int) -> int:
    baud_constant = getattr(termios, f"B{baud}", None)
    if baud_constant is None:
        raise SystemExit(f"unsupported serial baud rate: {baud}")
    descriptor = os.open(path, os.O_RDWR | os.O_NOCTTY | os.O_CLOEXEC)
    attributes = termios.tcgetattr(descriptor)
    attributes[0] = 0
    attributes[1] = 0
    attributes[2] = termios.CS8 | termios.CLOCAL | termios.CREAD
    attributes[3] = 0
    attributes[4] = baud_constant
    attributes[5] = baud_constant
    attributes[6][termios.VMIN] = 0
    attributes[6][termios.VTIME] = 0
    termios.tcsetattr(descriptor, termios.TCSANOW, attributes)
    return descriptor


def parse_serial_response(line: str, sequence: int, command: str):
    fields = line.split()
    if len(fields) == 3 and fields[0] == "ACK":
        try:
            response_sequence = int(fields[1])
        except ValueError:
            return None
        if response_sequence != sequence:
            return None
        if fields[2] != command:
            return False, "valve_serial_ack_mismatch"
        return True, ""
    if len(fields) >= 3 and fields[0] == "ERR":
        try:
            response_sequence = int(fields[1])
        except ValueError:
            return None
        if response_sequence not in (0, sequence):
            return None
        return False, "valve_esp32_" + "_".join(fields[2:])
    return None


def write_all(descriptor: int, payload: bytes) -> None:
    offset = 0
    while offset < len(payload):
        written = os.write(descriptor, payload[offset:])
        if written <= 0:
            raise OSError("serial write returned no progress")
        offset += written


def wait_for_ack(
    descriptor: int, sequence: int, command: str, timeout: float
):
    deadline = time.monotonic() + timeout
    buffer = bytearray()
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return False, "valve_serial_ack_timeout"
        readable, _, _ = select.select([descriptor], [], [], remaining)
        if not readable:
            return False, "valve_serial_ack_timeout"
        chunk = os.read(descriptor, 256)
        if not chunk:
            continue
        buffer.extend(chunk)
        if len(buffer) > 2048:
            return False, "valve_serial_response_too_large"
        while b"\n" in buffer:
            raw_line, _, remainder = buffer.partition(b"\n")
            buffer = bytearray(remainder)
            try:
                line = raw_line.rstrip(b"\r").decode("ascii")
            except UnicodeDecodeError:
                continue
            result = parse_serial_response(line, sequence, command)
            if result is not None:
                return result


def main() -> None:
    bind_address = os.environ.get("DUOJIN_VALVE_BIND_ADDRESS", "192.168.234.1")
    bind_port = parse_port("DUOJIN_VALVE_BIND_PORT", 46023)
    allowed_sender = os.environ.get("DUOJIN_VALVE_ALLOWED_SENDER", "192.168.234.234")
    token = required_environment("DUOJIN_VALVE_RELAY_TOKEN")
    if len(token) < 16:
        raise SystemExit("DUOJIN_VALVE_RELAY_TOKEN must contain at least 16 characters")
    serial_path = os.environ.get(
        "DUOJIN_VALVE_SERIAL_PATH",
        "/dev/serial/by-id/usb-Espressif_USB_JTAG_serial_debug_unit_58:E6:C5:1B:68:6C-if00",
    )
    serial_baud = int(os.environ.get("DUOJIN_VALVE_SERIAL_BAUD", "115200"))
    ack_timeout = parse_positive_float("DUOJIN_VALVE_SERIAL_ACK_TIMEOUT", 1.0)

    listener = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    listener.bind((bind_address, bind_port))
    serial_descriptor = -1
    print(f"valve relay listening on {bind_address}:{bind_port}", flush=True)

    while True:
        payload, sender = listener.recvfrom(2048)
        if sender[0] != allowed_sender:
            continue
        try:
            message = json.loads(payload.decode("utf-8"))
        except (UnicodeDecodeError, json.JSONDecodeError):
            continue
        if not isinstance(message, dict):
            continue
        supplied_token = message.get("token")
        command = message.get("command")
        sequence = message.get("seq")
        if not isinstance(supplied_token, str) or not hmac.compare_digest(token, supplied_token):
            continue
        if command not in ("W", "S") or not isinstance(sequence, int) or sequence < 1:
            continue

        try:
            if serial_descriptor < 0:
                serial_descriptor = open_serial(serial_path, serial_baud)
            termios.tcflush(serial_descriptor, termios.TCIFLUSH)
            frame = f"SET {sequence} {command}\n".encode("ascii")
            write_all(serial_descriptor, frame)
            termios.tcdrain(serial_descriptor)
            accepted, reason = wait_for_ack(
                serial_descriptor, sequence, command, ack_timeout
            )
            if accepted:
                print(f"acknowledged valve command {sequence} {command}", flush=True)
                response = {"seq": sequence, "accepted": True}
            else:
                print(
                    f"valve command {sequence} {command} rejected: {reason}",
                    flush=True,
                )
                response = {"seq": sequence, "accepted": False, "reason": reason}
        except OSError as error:
            if serial_descriptor >= 0:
                os.close(serial_descriptor)
                serial_descriptor = -1
            print(f"valve serial write failed: {error}", flush=True)
            response = {
                "seq": sequence,
                "accepted": False,
                "reason": "valve_serial_write_failed",
            }
        listener.sendto(json.dumps(response, separators=(",", ":")).encode("utf-8"), sender)


if __name__ == "__main__":
    main()
