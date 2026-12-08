#!/usr/bin/env python3
"""Loopback-only ControlServer tests against the fake robot SDK."""
import json
import os
import pty
import select
import socket
import subprocess
import sys
import time

TOKEN = "integration-test-token-only"


def listener():
    sock = socket.socket()
    sock.bind(("127.0.0.1", 0))
    sock.listen(2)
    sock.settimeout(5)
    return sock


def send(sock, **message):
    sock.sendall((json.dumps(message, separators=(",", ":")) + "\n").encode())


class Client:
    def __init__(self, port, slow=False):
        self.socket = socket.socket()
        if slow:
            self.socket.setsockopt(socket.SOL_SOCKET, socket.SO_RCVBUF, 4096)
        self.socket.settimeout(3)
        self.socket.connect(("127.0.0.1", port))
        self.socket.settimeout(5)
        self.stream = self.socket.makefile("rb")

    def hello(self):
        send(self.socket, type="hello", protocol=1, seq=1, token=TOKEN)
        message = self.message("hello_ack")
        assert message["accepted"]
        assert "mapping" not in message["capabilities"]["protocol_extensions"]
        assert "navigation" not in message["capabilities"]["protocol_extensions"]
        assert {item["id"] for item in message["capabilities"]["high_level_actions"]} == {"stand_up", "lie_down", "crawl"}

    def message(self, kind, seq=None):
        while True:
            line = self.stream.readline()
            assert line, "connection closed before " + kind
            value = json.loads(line)
            if value.get("type") == kind and (seq is None or value.get("seq") == seq):
                return value

    def close(self):
        self.stream.close()
        self.socket.close()


def main(binary):
    workflow_listener = listener()
    control_listener = listener()
    port = control_listener.getsockname()[1]
    control_listener.close()
    master, slave = pty.openpty()
    env = dict(os.environ, BATTERY_TEST_DEVICE=os.ttyname(slave))
    process = subprocess.Popen([binary, str(port), str(workflow_listener.getsockname()[1])],
                               stdout=subprocess.DEVNULL, stderr=subprocess.PIPE, env=env)
    clients = []
    workflow = None
    try:
        workflow, _ = workflow_listener.accept()
        for _ in range(100):
            try:
                first = Client(port)
                clients.append(first)
                break
            except OSError:
                assert process.poll() is None, "gateway exited during startup"
                time.sleep(0.03)
        else:
            raise AssertionError("gateway did not start")
        first.hello()
        for seq, name in ((90, "lock"), (91, "stay_mode")):
            send(first.socket, type="action", seq=seq, name=name)
            ack = first.message("ack", seq)
            assert not ack["accepted"] and ack["reason"] == "unknown_action"
        os.write(master, b"D7=LOW | MOS_assumed=OFF (unverified, input only)\n"
                         b"bus=24.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=24.0000 W | Rshunt_assumed=0.015 ohm\n")
        deadline = time.monotonic() + 3
        while True:
            frame = first.message("telemetry")
            if frame.get("battery_box", {}).get("valid"):
                break
            assert time.monotonic() < deadline, "battery sample was not forwarded"
        assert frame["battery_box"]["voltage_v"] == 24.0
        assert frame["battery_box"]["d7_high"] is False
        send(first.socket, type="battery_d7", seq=201, high=True)
        assert first.message("ack", 201)["reason"] == "battery_control_unavailable"
        os.write(master, b"D7_CONTROL_V1\nD7=LOW | MOS_assumed=OFF (unverified, input only)\n")
        while not first.message("telemetry")["battery_box"].get("d7_control_ready"):
            assert time.monotonic() < deadline
        send(first.socket, type="battery_d7", seq=202, high="true")
        assert first.message("ack", 202)["reason"] == "invalid_battery_command"
        send(first.socket, type="battery_d7", seq=203, high=True)
        assert select.select([master], [], [], 2)[0]
        command = os.read(master, 128).decode().strip()
        fields = command.split()
        assert fields[0] == "D7_SET" and fields[2] == "H"
        send(first.socket, type="battery_d7", seq=204, high=False)
        assert first.message("ack", 204)["reason"] == "battery_control_busy"
        os.write(master, ("D7_ACK " + fields[1] + " H\n").encode())
        assert first.message("ack", 203)["accepted"]
        while not first.message("telemetry")["battery_box"].get("d7_high"):
            assert time.monotonic() < deadline
        os.write(master, b"bus=25.0000 V | shunt=15.000 mV | current_est=1.0000 A | power_est=25.0000 W | Rshunt_assumed=0.015 ohm\n"
                         b"LV_ALARM_V1 latched=1 sample_valid=1 storage_ok=1\n")
        deadline = time.monotonic() + 3
        while first.message("telemetry")["battery_box"].get("low_voltage_latched") is not True:
            assert time.monotonic() < deadline
        send(first.socket, type="battery_low_voltage_reset", seq=205)
        assert select.select([master], [], [], 2)[0]
        reset = os.read(master, 128).decode().strip().split()
        assert reset[0] == "LV_RESET" and len(reset) == 2
        os.write(master, ("LV_RESET_ACK " + reset[1] + "\n").encode())
        assert first.message("ack", 205)["accepted"]
        os.write(master, b"LV_ALARM_V1 latched=0 sample_valid=1 storage_ok=1\n")
        while first.message("telemetry")["battery_box"].get("low_voltage_latched") is not False:
            assert time.monotonic() < deadline
        os.write(master, b"BUZZER_V1\nBUZZER_HOLD_V1\n")
        while not first.message("telemetry")["battery_box"].get("buzzer_hold_ready"):
            assert time.monotonic() < deadline
        send(first.socket, type="battery_buzzer_hold", seq=208, held=True)
        assert select.select([master], [], [], 2)[0]
        assert os.read(master, 128) == b"BUZZER_HOLD\n"
        send(first.socket, type="battery_buzzer_hold", seq=209, held=False)
        assert select.select([master], [], [], 2)[0]
        assert os.read(master, 128) == b"BUZZER_STOP\n"
        send(first.socket, type="battery_buzzer", seq=206)
        assert select.select([master], [], [], 2)[0]
        pulse = os.read(master, 128).decode().strip().split()
        assert pulse[0] == "BUZZER_PULSE" and len(pulse) == 2
        send(first.socket, type="battery_buzzer", seq=207)
        assert first.message("ack", 207)["reason"] == "battery_control_busy"
        os.write(master, ("BUZZER_ACK " + pulse[1] + "\n").encode())
        assert first.message("ack", 206)["accepted"]
        send(first.socket, type="battery_buzzer_hold", seq=210, held=True)
        assert select.select([master], [], [], 2)[0]
        assert os.read(master, 128) == b"BUZZER_HOLD\n"
        takeover = Client(port)
        clients.append(takeover)
        takeover.hello()
        assert select.select([master], [], [], 2)[0]
        assert os.read(master, 128) == b"BUZZER_STOP\n"
        first.close()
        clients.remove(first)
        first = takeover
        os.write(master, b"INA238 read failed; searching again.\n")
        while first.message("telemetry")["battery_box"]["valid"]:
            assert time.monotonic() < deadline, "battery failure was not forwarded"

        for seq, operation in enumerate(("start_mapping", "start_navigation", "navigation_goal"), 100):
            send(first.socket, type="workflow", seq=seq, operation=operation)
            ack = first.message("ack", seq)
            assert not ack["accepted"] and ack["reason"] == "feature_disabled"
        for seq, program in enumerate(("mapping", "navigation"), 110):
            send(first.socket, type="program", seq=seq, operation="start", id=program)
            ack = first.message("ack", seq)
            assert not ack["accepted"] and ack["reason"] == "feature_disabled"
        send(first.socket, type="workflow", seq=120, operation="navigation_safety", release=True)
        ack = first.message("ack", 120)
        assert not ack["accepted"] and ack["reason"] == "feature_disabled"
        send(first.socket, type="workflow", seq=121, operation="navigation_safety", release=False)
        assert first.message("ack", 121).get("reason") != "feature_disabled"
        for seq, invalid in enumerate(("bad", 1, None), 2):
            send(first.socket, type="workflow", seq=seq,
                 operation="navigation_safety", release=invalid)
            ack = first.message("ack", seq)
            assert not ack["accepted"] and ack["reason"] == "invalid_navigation_safety"
        send(first.socket, type="heartbeat", seq=5)
        assert first.message("ack", 5)["accepted"]

        # A large forwarded frame must survive partial writes and remain ordered
        # before the ACK queued after it.
        payload = "x" * (3 * 1024 * 1024)
        workflow.sendall((json.dumps({"type": "workflow_geometry", "payload": payload}) + "\n").encode())
        # Observe the first partial line before submitting the heartbeat. A
        # fixed sleep can let the ACK overtake bridge parsing on slower CPUs;
        # message("workflow_geometry") would then discard that earlier ACK.
        while True:
            prefix = first.stream.readline(1024)
            assert prefix, "connection closed before the large frame"
            if not prefix.endswith(b"\n"):
                break
        send(first.socket, type="heartbeat", seq=6)
        frame = json.loads(prefix + first.stream.readline())
        assert frame["type"] == "workflow_geometry" and frame["payload"] == payload
        assert first.message("ack", 6)["accepted"]

        # An overlong frame is rejected even when the newline arrives in the
        # same read. A new authenticated session must still work.
        first.socket.sendall(b"x" * 65537 + b"\n")
        while first.stream.readline():
            pass
        first.close()
        clients.remove(first)
        second = Client(port, slow=True)
        clients.append(second)
        second.hello()

        # Fill a slow reader with large frames. A replacement handshake must
        # not wait for the old reader's blocked writes.
        for _ in range(3):
            workflow.sendall((json.dumps({"type": "workflow_geometry", "payload": payload}) + "\n").encode())
        time.sleep(0.25)
        # The observer reads only the arbiter state, so it can check that STOP
        # is processed even while the client isn't reading its queued frames.
        send(second.socket, type="action", seq=7, name="clear_estop")
        assert select.select([process.stderr], [], [], 1)[0] and os.read(process.stderr.fileno(), 1) == b"0"
        send(second.socket, type="action", seq=8, name="soft_estop")
        assert select.select([process.stderr], [], [], 1)[0] and os.read(process.stderr.fileno(), 1) == b"1"
        replacement = Client(port)
        clients.append(replacement)
        started = time.monotonic()
        replacement.hello()
        assert time.monotonic() - started < 1.5, "slow client blocked session takeover"
        send(replacement.socket, type="heartbeat", seq=7)
        assert replacement.message("ack", 7)["accepted"]

        # Overflow of non-replaceable updates must reset the control session;
        # an operator must not see an unknown command outcome as confirmed.
        burst = b"".join((json.dumps({"type": "workflow_ack", "request_id": i,
                                      "accepted": True}) + "\n").encode()
                         for i in range(65))
        workflow.sendall(burst)
        replacement.socket.settimeout(3)
        try:
            while replacement.stream.readline():
                pass
        except ConnectionResetError:
            pass
        assert process.poll() is None
        print("control server integration passed")
    finally:
        for client in clients:
            client.close()
        if workflow is not None:
            workflow.close()
        workflow_listener.close()
        os.close(master)
        os.close(slave)
        process.terminate()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


def action_result_session_test(binary):
    workflow_listener = listener()
    control_listener = listener()
    port = control_listener.getsockname()[1]
    control_listener.close()
    env = dict(os.environ, ACTION_RESULT_TEST="1")
    process = subprocess.Popen([binary, str(port), str(workflow_listener.getsockname()[1])],
                               stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL, env=env)
    clients = []
    workflow = None
    try:
        workflow, _ = workflow_listener.accept()
        for _ in range(100):
            try:
                first = Client(port)
                clients.append(first)
                break
            except OSError:
                assert process.poll() is None
                time.sleep(0.03)
        else:
            raise AssertionError("fake runtime gateway did not start")
        first.hello()
        while not first.message("telemetry").get("sdk_connected"):
            pass
        send(first.socket, type="action", seq=2, name="stand_up")
        assert first.message("ack", 2)["accepted"]
        while True:
            frame = first.message("telemetry")
            if frame.get("action_result_seq") == 2:
                assert frame["action_result_accepted"] is True
                break
        send(first.socket, type="action", seq=3, name="lie_down")
        assert first.message("ack", 3)["accepted"]
        while True:
            frame = first.message("telemetry")
            if frame.get("action_result_seq") == 3 and frame.get("lie_down_active"):
                assert frame["action_result_accepted"] is True
                break
        takeover = Client(port)
        clients.append(takeover)
        takeover.hello()
        frame = takeover.message("telemetry")
        assert frame["lie_down_active"], "lie-down guard lost on client takeover"
        assert "action_result_seq" not in frame, "old action result leaked to new session"
        send(takeover.socket, type="action", seq=2, name="stand_up")
        assert takeover.message("ack", 2)["accepted"]
        while True:
            frame = takeover.message("telemetry")
            if frame.get("action_result_seq") == 2 and not frame["lie_down_active"]:
                assert frame["action_result_accepted"] is True
                break
        send(takeover.socket, type="action", seq=3, name="crawl")
        assert takeover.message("ack", 3)["accepted"]
        while True:
            frame = takeover.message("telemetry")
            if frame.get("action_result_seq") == 3 and frame.get("crawl_session_active"):
                assert frame["action_result_accepted"] is True
                break
        replacement = Client(port)
        clients.append(replacement)
        replacement.hello()
        frame = replacement.message("telemetry")
        assert "action_result_seq" not in frame, "result leaked to replacement session"
        assert frame["crawl_session_active"] is False, "crawl leaked to replacement session"
        print("action result correlation passed")
    finally:
        for client in clients:
            client.close()
        if workflow is not None:
            workflow.close()
        workflow_listener.close()
        process.terminate()
        try:
            process.wait(timeout=3)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()


if __name__ == "__main__":
    main(sys.argv[1])
    action_result_session_test(sys.argv[1])
