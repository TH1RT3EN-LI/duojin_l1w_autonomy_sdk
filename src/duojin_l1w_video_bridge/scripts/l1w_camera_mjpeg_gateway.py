#!/usr/bin/env python3

import argparse
import json
import os
import select
import signal
import socket
import subprocess
import sys
import threading
import time
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer


def stop_process(process):
    if process is None or process.poll() is not None:
        return
    process.kill()
    try:
        process.wait(timeout=2)
    except subprocess.TimeoutExpired:
        pass


class StreamState:
    def __init__(self):
        self.lock = threading.Lock()
        self.process_lock = threading.Lock()
        self.process = None

    def set_process(self, process):
        with self.process_lock:
            self.process = process

    def clear_process(self, process):
        with self.process_lock:
            if self.process is process:
                self.process = None

    def stop_process(self):
        with self.process_lock:
            process = self.process
        stop_process(process)

    def active(self):
        with self.process_lock:
            return self.process is not None and self.process.poll() is None


class CameraGateway(ThreadingHTTPServer):
    allow_reuse_address = True
    daemon_threads = True
    request_queue_size = 8

    def __init__(self, address, handler, config):
        super().__init__(address, handler)
        self.config = config
        self.stream_state = StreamState()

    def server_close(self):
        self.stream_state.stop_process()
        super().server_close()


class CameraHandler(BaseHTTPRequestHandler):
    protocol_version = "HTTP/1.1"
    server_version = "DuoJinCameraGateway/1.0"

    def do_GET(self):
        if self.path == "/health":
            payload = json.dumps({
                "ok": True,
                "streaming": self.server.stream_state.active(),
                "fps": self.server.config.fps,
            }, separators=(",", ":")).encode("ascii")
            self.send_response(200)
            self.send_header("Content-Type", "application/json")
            self.send_header("Content-Length", str(len(payload)))
            self.send_header("Cache-Control", "no-store")
            self.end_headers()
            self.wfile.write(payload)
            return

        if self.path != "/camera.mjpg":
            self.send_error(404)
            return

        state = self.server.stream_state
        if not state.lock.acquire(blocking=False):
            state.stop_process()
            if not state.lock.acquire(timeout=2.5):
                self.send_response(503)
                self.send_header("Content-Length", "0")
                self.send_header("Retry-After", "1")
                self.send_header("Connection", "close")
                self.end_headers()
                return

        process = None
        try:
            self.connection.setsockopt(socket.SOL_SOCKET, socket.SO_SNDBUF, 256 * 1024)
            self.connection.settimeout(2.0)
            command = [
                self.server.config.gstreamer,
                "-q",
                "rtspsrc", f"location={self.server.config.rtsp_url}",
                f"protocols={self.server.config.rtsp_transport}",
                "latency=0", "buffer-mode=none", "drop-on-latency=true",
                "do-retransmission=false",
                "!", "rtph264depay",
                "!", "h264parse",
                "!", "mppvideodec",
                "!", "queue", "max-size-buffers=2", "leaky=downstream",
                "!", "mppjpegenc", f"q-factor={self.server.config.jpeg_quality}",
                "!", "fdsink", "fd=1", "sync=false",
            ]
            process = subprocess.Popen(
                command,
                stdin=subprocess.DEVNULL,
                stdout=subprocess.PIPE,
                close_fds=True,
            )
            state.set_process(process)

            latest = {"frame": None, "updated": 0.0, "done": False}
            condition = threading.Condition()

            def read_latest_frame():
                buffer = bytearray()
                try:
                    while True:
                        chunk = os.read(process.stdout.fileno(), 64 * 1024)
                        if not chunk:
                            break
                        buffer.extend(chunk)
                        while True:
                            start = buffer.find(b"\xff\xd8")
                            if start < 0:
                                if len(buffer) > 1:
                                    del buffer[:-1]
                                break
                            end = buffer.find(b"\xff\xd9", start + 2)
                            if end < 0:
                                if start:
                                    del buffer[:start]
                                break
                            frame = bytes(buffer[start:end + 2])
                            del buffer[:end + 2]
                            with condition:
                                latest["frame"] = frame
                                latest["updated"] = time.monotonic()
                                condition.notify_all()
                finally:
                    with condition:
                        latest["done"] = True
                        condition.notify_all()

            reader = threading.Thread(target=read_latest_frame, daemon=True)
            reader.start()

            with condition:
                condition.wait_for(
                    lambda: latest["frame"] is not None or latest["done"],
                    timeout=5.0,
                )
            if latest["frame"] is None:
                raise TimeoutError("camera source did not produce a JPEG frame")

            self.send_response(200)
            self.send_header("Content-Type", "multipart/x-mixed-replace; boundary=ffmpeg")
            self.send_header("Cache-Control", "no-store, no-cache, must-revalidate")
            self.send_header("Pragma", "no-cache")
            self.send_header("Connection", "close")
            self.end_headers()

            disconnect_poller = select.poll()
            disconnect_poller.register(
                self.connection,
                select.POLLIN | select.POLLHUP | select.POLLERR,
            )
            frame_interval = 1.0 / self.server.config.fps
            next_frame_at = time.monotonic()
            while True:
                if disconnect_poller.poll(0):
                    try:
                        pending = self.connection.recv(
                            1, socket.MSG_PEEK | socket.MSG_DONTWAIT)
                    except BlockingIOError:
                        pending = b"pending"
                    if not pending:
                        break
                with condition:
                    frame = latest["frame"]
                    updated = latest["updated"]
                    source_done = latest["done"]
                now = time.monotonic()
                if source_done or now - updated > 3.0:
                    break
                header = (
                    b"--ffmpeg\r\n"
                    b"Content-Type: image/jpeg\r\n"
                    b"Content-Length: " + str(len(frame)).encode("ascii") +
                    b"\r\n\r\n"
                )
                self.wfile.write(header)
                self.wfile.write(frame)
                self.wfile.write(b"\r\n")
                next_frame_at += frame_interval
                delay = next_frame_at - time.monotonic()
                if delay > 0:
                    time.sleep(delay)
                elif delay < -frame_interval:
                    next_frame_at = time.monotonic()
        except (BrokenPipeError, ConnectionResetError, TimeoutError):
            pass
        except OSError as error:
            self.log_error("stream error: %s", error)
        finally:
            stop_process(process)
            state.clear_process(process)
            state.lock.release()

    def log_message(self, message, *args):
        sys.stderr.write("%s camera-gateway: %s\n" %
                         (self.log_date_time_string(), message % args))
        sys.stderr.flush()


def parse_args():
    parser = argparse.ArgumentParser(description="On-demand hardware RTSP to MJPEG gateway")
    parser.add_argument("--listen", default="0.0.0.0")
    parser.add_argument("--port", type=int, default=46021)
    parser.add_argument("--rtsp-url", default="rtsp://127.0.0.1:8554/test")
    parser.add_argument("--rtsp-transport", choices=("tcp", "udp"), default="tcp")
    parser.add_argument("--fps", type=int, default=30)
    parser.add_argument("--jpeg-quality", type=int, default=55)
    parser.add_argument("--gstreamer", default="/usr/bin/gst-launch-1.0")
    args = parser.parse_args()
    if not 1 <= args.port <= 65535:
        parser.error("port must be between 1 and 65535")
    if not 1 <= args.fps <= 60:
        parser.error("fps must be between 1 and 60")
    if not 1 <= args.jpeg_quality <= 99:
        parser.error("jpeg-quality must be between 1 and 99")
    if not os.path.isfile(args.gstreamer) or not os.access(args.gstreamer, os.X_OK):
        parser.error("gstreamer must be an executable file")
    return args


def main():
    config = parse_args()
    server = CameraGateway((config.listen, config.port), CameraHandler, config)

    def stop_server(_signal, _frame):
        raise KeyboardInterrupt

    signal.signal(signal.SIGTERM, stop_server)
    print(
        f"Camera hardware-MJPEG gateway listening on {config.listen}:{config.port}, "
        f"source={config.rtsp_url}, transport={config.rtsp_transport}, "
        f"target_fps={config.fps}, jpeg_quality={config.jpeg_quality}",
        flush=True,
    )
    try:
        server.serve_forever(poll_interval=0.2)
    except KeyboardInterrupt:
        pass
    finally:
        server.server_close()


if __name__ == "__main__":
    main()
