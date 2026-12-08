#!/usr/bin/env python3
"""Wait for the SDK address and its route before launching the gateway."""

import argparse
import socket
import sys
import time


def network_ready(local_ip, robot_ip):
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as bound:
            bound.bind((local_ip, 0))
        with socket.socket(socket.AF_INET, socket.SOCK_DGRAM) as routed:
            routed.connect((robot_ip, 8081))
            return routed.getsockname()[0] == local_ip
    except OSError:
        return False


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("local_ip")
    parser.add_argument("robot_ip")
    parser.add_argument("--timeout", type=float, default=120.0)
    args = parser.parse_args()
    deadline = time.monotonic() + max(0, args.timeout)
    while True:
        if network_ready(args.local_ip, args.robot_ip):
            return 0
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            print(f"Gateway network not ready: {args.local_ip} -> {args.robot_ip}", file=sys.stderr)
            return 1
        time.sleep(min(1.0, remaining))


if __name__ == "__main__":
    sys.exit(main())
