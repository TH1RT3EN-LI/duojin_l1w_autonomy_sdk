#!/usr/bin/env python3
"""Exercise gateway sessions on loopback. Run in an isolated network namespace."""
import json
import os
import socket
import subprocess
import time

TOKEN = "integration-test-token-only"
PORT = 45991


def send(sock, **message):
    sock.sendall((json.dumps(message) + "\n").encode())


class Client:
    def __init__(self):
        self.socket = socket.create_connection(("127.0.0.1", PORT), timeout=2)
        self.socket.settimeout(2)
        self.stream = self.socket.makefile("rb")

    def hello(self, token=TOKEN):
        send(self.socket, type="hello", protocol=1, seq=1, token=token)

    def message(self, kind, seq=None):
        deadline = time.monotonic() + 3
        while time.monotonic() < deadline:
            line = self.stream.readline()
            if not line:
                raise AssertionError("connection closed before " + kind)
            item = json.loads(line)
            if item.get("type") == kind and (seq is None or item.get("seq") == seq):
                return item
        raise AssertionError("timed out waiting for " + kind)

    def close(self):
        self.stream.close()
        self.socket.close()


binary = os.environ["DUOJIN_TEST_GATEWAY"]
process = subprocess.Popen([binary, "--local-ip", "127.0.0.1", "--local-port", "45992",
                            "--robot-ip", "127.0.0.1", "--listen-address", "127.0.0.1",
                            "--listen-port", str(PORT), "--token", TOKEN],
                           stdout=subprocess.DEVNULL, stderr=subprocess.DEVNULL)
clients = []
try:
    for _ in range(100):
        try:
            first = Client()
            clients.append(first)
            break
        except OSError:
            if process.poll() is not None:
                raise AssertionError("gateway failed to start")
            time.sleep(0.05)
    else:
        raise AssertionError("gateway listener did not start")
    first.hello()
    ack = first.message("hello_ack")
    assert ack["accepted"] and "valve" not in ack["capabilities"]["protocol_extensions"]

    pending = Client()
    clients.append(pending)
    first.message("telemetry")
    pending.socket.settimeout(7)
    assert pending.stream.readline() == b""  # incomplete hello expires
    first.message("telemetry")
    pending.close()
    clients.remove(pending)
    pending = Client()
    clients.append(pending)
    pending.hello("incorrect-token-value")
    assert pending.stream.readline() == b""
    first.message("telemetry")
    send(first.socket, type="action", seq=2, name="clear_estop")
    assert first.message("ack", 2)["accepted"]
    released = first.message("telemetry")
    assert released["estop_state_current"] is True and released["estopped"] is False
    send(first.socket, type="action", seq=3, name="soft_estop")
    assert first.message("ack", 3)["accepted"]
    stopped = first.message("telemetry")
    assert stopped["estop_state_current"] is True and stopped["estopped"] is True
    send(first.socket, type="valve", seq=4, command="W")
    ack = first.message("ack", 4)
    assert not ack["accepted"] and ack["reason"] == "valve_disabled"

    replacement = Client()
    clients.append(replacement)
    hello = (json.dumps(dict(type="hello", protocol=1, seq=1, token=TOKEN)) + "\n").encode()
    replacement.socket.sendall(hello[:8])
    first.message("telemetry")
    queued_valve = (json.dumps(dict(type="valve", seq=2, command="S")) + "\n").encode()
    replacement.socket.sendall(hello[8:] + queued_valve)
    assert replacement.message("hello_ack")["accepted"]
    assert replacement.message("ack", 2)["reason"] == "valve_disabled"
    assert replacement.message("telemetry")["estopped"]
    while first.stream.readline():
        pass
    replacement.close()
    clients.remove(replacement)

    reconnect = Client()
    clients.append(reconnect)
    reconnect.hello()
    assert reconnect.message("hello_ack")["accepted"]
    assert reconnect.message("telemetry")["estopped"]
    print("session integration passed: current STOP telemetry, pending timeout, bad token, valve disabled, takeover, reconnect")
finally:
    for client in clients:
        client.close()
    process.terminate()
    try:
        process.wait(timeout=3)
    except subprocess.TimeoutExpired:
        process.kill()
        process.wait()
