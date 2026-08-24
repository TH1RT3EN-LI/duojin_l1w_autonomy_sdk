#!/usr/bin/env python3
import argparse
import queue
import socket
import sys
import time


def load_sounddevice():
    try:
        import sounddevice as sd
    except ImportError as exc:
        raise SystemExit(
            "Missing Python package 'sounddevice'. Install it on Windows with: py -m pip install sounddevice"
        ) from exc
    return sd


def main():
    parser = argparse.ArgumentParser(description="Send Windows microphone PCM to the WSL voice agent over TCP.")
    parser.add_argument("--host", default="127.0.0.1")
    parser.add_argument("--port", type=int, default=17777)
    parser.add_argument("--device", default=None)
    parser.add_argument("--list", action="store_true", help="List input devices and exit.")
    parser.add_argument("--sample-rate", type=int, default=16000)
    parser.add_argument("--frame-ms", type=int, default=20)
    args = parser.parse_args()

    sd = load_sounddevice()
    if args.list:
        print(sd.query_devices())
        return 0

    blocksize = int(args.sample_rate * args.frame_ms / 1000)
    frames = queue.Queue(maxsize=100)

    def callback(indata, frame_count, time_info, status):
        if status:
            print(status, file=sys.stderr)
        try:
            frames.put_nowait(bytes(indata))
        except queue.Full:
            pass

    with socket.create_connection((args.host, args.port), timeout=10) as sock:
        print(f"Connected to {args.host}:{args.port}; streaming {args.sample_rate} Hz PCM.")
        with sd.RawInputStream(
            samplerate=args.sample_rate,
            channels=1,
            dtype="int16",
            blocksize=blocksize,
            device=args.device,
            callback=callback,
        ):
            while True:
                sock.sendall(frames.get())
                time.sleep(0)


if __name__ == "__main__":
    raise SystemExit(main())
