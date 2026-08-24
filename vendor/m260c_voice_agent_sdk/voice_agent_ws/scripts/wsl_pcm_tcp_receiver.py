#!/usr/bin/env python3
import argparse
import socket
import sys


def main():
    parser = argparse.ArgumentParser(description="Receive raw PCM over TCP and write it to a file or stdout.")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=17777)
    parser.add_argument("--output", default="-", help="Output file, or '-' for stdout.")
    args = parser.parse_args()

    out = sys.stdout.buffer if args.output == "-" else open(args.output, "wb")
    try:
        with socket.socket(socket.AF_INET, socket.SOCK_STREAM) as server:
            server.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
            server.bind((args.host, args.port))
            server.listen(1)
            print(f"Listening on {args.host}:{args.port}", file=sys.stderr)
            conn, addr = server.accept()
            print(f"Client connected: {addr}", file=sys.stderr)
            with conn:
                while True:
                    data = conn.recv(4096)
                    if not data:
                        break
                    out.write(data)
                    out.flush()
    finally:
        if out is not sys.stdout.buffer:
            out.close()
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
