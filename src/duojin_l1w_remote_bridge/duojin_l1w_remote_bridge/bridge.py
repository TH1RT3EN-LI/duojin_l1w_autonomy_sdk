"""Expose compact mapping and navigation data to the safety-critical gateway."""

from __future__ import annotations

import base64
import json
import math
import queue
import select
import socket
import struct
import threading
import time
import zlib
from collections.abc import Iterable
from pathlib import Path as FilePath
from typing import Any

import rclpy
from action_msgs.msg import GoalStatus
from nav2_msgs.action import NavigateToPose
from nav_msgs.msg import OccupancyGrid, Odometry, Path as NavPath
from rclpy.action import ActionClient
from rclpy.node import Node
from rclpy.qos import DurabilityPolicy, HistoryPolicy, QoSProfile, ReliabilityPolicy
from robots_dog_msgs.srv import MapState
from sensor_msgs.msg import Imu, PointCloud2, PointField
from std_srvs.srv import SetBool

from .map_save import ArtifactSignature, artifact_signatures, completed_map_save


MAX_LIVE_POINTS = 300
MAX_MAP_POINTS = 1500
MAX_ACCUMULATED_VOXELS = 30000
MAX_PATH_POINTS = 800
MAX_GRID_CELLS = 1_500_000
MAP_VOXEL_METERS = 0.12
STATE_PERIOD_SECONDS = 0.25
GEOMETRY_PERIOD_SECONDS = 1.0
PREVIEW_CLOUD_SAMPLE_PERIOD_SECONDS = 0.2
MAP_SAVE_TIMEOUT_SECONDS = 45.0


def quaternion_yaw(orientation: Any) -> float:
    sin_yaw = 2.0 * (
        orientation.w * orientation.z + orientation.x * orientation.y
    )
    cos_yaw = 1.0 - 2.0 * (
        orientation.y * orientation.y + orientation.z * orientation.z
    )
    return math.atan2(sin_yaw, cos_yaw)


def sampled(values: list[Any], maximum: int) -> list[Any]:
    if len(values) <= maximum:
        return values
    step = max(1, math.ceil(len(values) / maximum))
    return values[::step][:maximum]


def flatten_xy(points: Iterable[tuple[float, float]]) -> list[float]:
    output: list[float] = []
    for x, y in points:
        output.extend((round(x, 3), round(y, 3)))
    return output


def flatten_xyz(points: Iterable[tuple[float, float, float]]) -> list[float]:
    output: list[float] = []
    for x, y, z in points:
        output.extend((round(x, 3), round(y, 3), round(z, 3)))
    return output


def pointcloud_xyz(
    message: PointCloud2, maximum: int
) -> list[tuple[float, float, float]]:
    fields = {field.name: field for field in message.fields}
    x_field = fields.get("x")
    y_field = fields.get("y")
    z_field = fields.get("z")
    if not x_field or not y_field or not z_field or not message.point_step:
        return []
    formats = {
        PointField.FLOAT32: "f",
        PointField.FLOAT64: "d",
    }
    x_format = formats.get(x_field.datatype)
    y_format = formats.get(y_field.datatype)
    z_format = formats.get(z_field.datatype)
    if not x_format or not y_format or not z_format:
        return []
    endian = ">" if message.is_bigendian else "<"
    total = int(message.width) * int(message.height)
    step = max(1, math.ceil(total / maximum))
    output: list[tuple[float, float, float]] = []
    for index in range(0, total, step):
        row, column = divmod(index, int(message.width))
        offset = row * int(message.row_step) + column * int(message.point_step)
        if offset + int(message.point_step) > len(message.data):
            continue
        try:
            x = struct.unpack_from(endian + x_format, message.data, offset + x_field.offset)[0]
            y = struct.unpack_from(endian + y_format, message.data, offset + y_field.offset)[0]
            z = struct.unpack_from(endian + z_format, message.data, offset + z_field.offset)[0]
        except struct.error:
            continue
        if math.isfinite(x) and math.isfinite(y) and math.isfinite(z):
            output.append((float(x), float(y), float(z)))
    return output[:maximum]


def encoded_grid(message: OccupancyGrid) -> dict[str, Any]:
    width = int(message.info.width)
    height = int(message.info.height)
    resolution = float(message.info.resolution)
    values = message.data
    factor = max(1, math.ceil(math.sqrt(width * height / MAX_GRID_CELLS)))
    if factor > 1:
        reduced_width = math.ceil(width / factor)
        reduced_height = math.ceil(height / factor)
        reduced: list[int] = []
        for output_y in range(reduced_height):
            for output_x in range(reduced_width):
                block: list[int] = []
                for source_y in range(output_y * factor, min(height, (output_y + 1) * factor)):
                    start = source_y * width + output_x * factor
                    block.extend(values[start : min(start + factor, source_y * width + width)])
                if any(value >= 65 for value in block):
                    reduced.append(100)
                elif any(value == 0 for value in block):
                    reduced.append(0)
                else:
                    reduced.append(-1)
        values = reduced
        width = reduced_width
        height = reduced_height
        resolution *= factor
    raw = bytes(value & 0xFF for value in values)
    # qUncompress expects the uncompressed byte count before a zlib stream.
    qt_compressed = struct.pack(">I", len(raw)) + zlib.compress(raw, level=3)
    origin = message.info.origin
    return {
        "type": "workflow_map",
        "width": width,
        "height": height,
        "resolution": round(resolution, 6),
        "origin_x": round(float(origin.position.x), 6),
        "origin_y": round(float(origin.position.y), 6),
        "origin_yaw": round(quaternion_yaw(origin.orientation), 6),
        "encoding": "qt-zlib-base64-int8",
        "data": base64.b64encode(qt_compressed).decode("ascii"),
    }


class LocalJsonTransport:
    """One loopback client with coalesced snapshot channels."""

    def __init__(self, host: str, port: int, command_queue: queue.Queue[dict[str, Any]]):
        self._host = host
        self._port = port
        self._command_queue = command_queue
        self._snapshots: dict[str, tuple[int, bytes]] = {}
        self._snapshot_lock = threading.Lock()
        self._events: queue.Queue[bytes] = queue.Queue(maxsize=64)
        self._revision = 0
        self._running = threading.Event()
        self._thread: threading.Thread | None = None

    def start(self) -> None:
        self._running.set()
        self._thread = threading.Thread(target=self._run, name="l1w-remote-bridge", daemon=True)
        self._thread.start()

    def stop(self) -> None:
        self._running.clear()
        if self._thread:
            self._thread.join(timeout=2.0)

    @staticmethod
    def _frame(message: dict[str, Any]) -> bytes:
        return json.dumps(message, ensure_ascii=False, separators=(",", ":")).encode() + b"\n"

    def publish(self, channel: str, message: dict[str, Any]) -> None:
        frame = self._frame(message)
        with self._snapshot_lock:
            self._revision += 1
            self._snapshots[channel] = (self._revision, frame)

    def event(self, message: dict[str, Any]) -> None:
        frame = self._frame(message)
        try:
            self._events.put_nowait(frame)
        except queue.Full:
            try:
                self._events.get_nowait()
            except queue.Empty:
                pass
            self._events.put_nowait(frame)

    def _current_snapshots(self) -> list[tuple[str, int, bytes]]:
        with self._snapshot_lock:
            return [
                (channel, revision, frame)
                for channel, (revision, frame) in self._snapshots.items()
            ]

    @staticmethod
    def _drain(queue_to_clear: queue.Queue[Any]) -> None:
        while True:
            try:
                queue_to_clear.get_nowait()
            except queue.Empty:
                return

    def _run(self) -> None:
        listener = socket.socket(socket.AF_INET, socket.SOCK_STREAM)
        listener.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1)
        listener.bind((self._host, self._port))
        listener.listen(1)
        listener.setblocking(False)
        client: socket.socket | None = None
        received = bytearray()
        sent_revisions: dict[str, int] = {}
        try:
            while self._running.is_set():
                readable = [listener]
                if client:
                    readable.append(client)
                ready, _, _ = select.select(readable, [], [], 0.05)
                if listener in ready:
                    new_client, _ = listener.accept()
                    new_client.settimeout(1.0)
                    if client:
                        client.close()
                    client = new_client
                    received.clear()
                    sent_revisions.clear()
                    # ACKs and commands belong to one gateway transport session.
                    # Never leak either queue across a reconnect.
                    self._drain(self._events)
                    self._drain(self._command_queue)
                if client and client in ready:
                    try:
                        chunk = client.recv(65536)
                        if not chunk:
                            raise ConnectionError("gateway disconnected")
                        received.extend(chunk)
                        if len(received) > 1024 * 1024:
                            raise ConnectionError("command frame too large")
                        while b"\n" in received:
                            line, _, remainder = received.partition(b"\n")
                            received[:] = remainder
                            try:
                                value = json.loads(line)
                                if isinstance(value, dict):
                                    self._command_queue.put_nowait(value)
                            except (json.JSONDecodeError, queue.Full):
                                pass
                    except (OSError, ConnectionError):
                        client.close()
                        client = None
                        continue
                if not client:
                    continue
                try:
                    while True:
                        client.sendall(self._events.get_nowait())
                except queue.Empty:
                    pass
                except OSError:
                    client.close()
                    client = None
                    continue
                try:
                    for channel, revision, frame in self._current_snapshots():
                        if revision != sent_revisions.get(channel):
                            client.sendall(frame)
                            sent_revisions[channel] = revision
                except OSError:
                    client.close()
                    client = None
        finally:
            if client:
                client.close()
            listener.close()


class RemoteWorkflowBridge(Node):
    def __init__(self) -> None:
        super().__init__("l1w_remote_ros_bridge")
        self.declare_parameter("workflow_mode", "mapping")
        self.declare_parameter("listen_address", "127.0.0.1")
        self.declare_parameter("listen_port", 46010)
        self.declare_parameter(
            "map_output_dir", str(FilePath.home() / ".jszr" / "map")
        )
        self._mode = str(self.get_parameter("workflow_mode").value)
        if self._mode not in {"mapping", "navigation"}:
            raise ValueError("workflow_mode must be mapping or navigation")

        self._commands: queue.Queue[dict[str, Any]] = queue.Queue(maxsize=64)
        self._transport = LocalJsonTransport(
            str(self.get_parameter("listen_address").value),
            int(self.get_parameter("listen_port").value),
            self._commands,
        )
        self._transport.start()

        self._pose = (0.0, 0.0, 0.0)
        self._pose_received = 0.0
        self._cloud_received = 0.0
        self._last_cloud_sample = 0.0
        self._lidar_input_received = 0.0
        self._imu_input_received = 0.0
        self._map_received = 0.0
        self._live_points: list[tuple[float, float, float]] = []
        self._path: list[tuple[float, float]] = []
        self._accumulated: dict[
            tuple[int, int, int], tuple[float, float, float]
        ] = {}
        self._nav_state = "stopped"
        self._mapping_state = "stopped"
        self._map_output_dir = FilePath(
            str(self.get_parameter("map_output_dir").value)
        ).expanduser()
        self._saved_map_path = ""
        self._pending_map_save: tuple[
            int, float, dict[str, ArtifactSignature]
        ] | None = None
        self._safety_released = False
        self._last_error = ""
        self._goal_handle: Any = None
        self._goal_generation = 0

        sensor_qos = QoSProfile(
            history=HistoryPolicy.KEEP_LAST,
            depth=2,
            reliability=ReliabilityPolicy.BEST_EFFORT,
        )
        reliable_qos = QoSProfile(
            history=HistoryPolicy.KEEP_LAST,
            depth=5,
            reliability=ReliabilityPolicy.RELIABLE,
        )
        map_qos = QoSProfile(
            history=HistoryPolicy.KEEP_LAST,
            depth=1,
            reliability=ReliabilityPolicy.RELIABLE,
            durability=DurabilityPolicy.TRANSIENT_LOCAL,
        )

        cloud_topic = "/world_points" if self._mode == "mapping" else "/aligned_points"
        pose_topic = "/slam_odom" if self._mode == "mapping" else "/odom/localization_odom"
        self.create_subscription(PointCloud2, cloud_topic, self._on_cloud, sensor_qos)
        self.create_subscription(
            PointCloud2, "/front_lidar", self._on_lidar_input, sensor_qos
        )
        self.create_subscription(Imu, "/front_lidar/imu", self._on_imu_input, sensor_qos)
        self.create_subscription(Odometry, pose_topic, self._on_pose, reliable_qos)
        self.create_subscription(NavPath, "/path", self._on_path, reliable_qos)
        self.create_subscription(NavPath, "/plan", self._on_path, reliable_qos)
        if self._mode == "navigation":
            self.create_subscription(OccupancyGrid, "/map", self._on_map, map_qos)

        self._map_state_client = self.create_client(MapState, "/slam_state_service")
        self._safety_client = self.create_client(SetBool, "/safety/set_emergency_stop")
        self._nav_client = ActionClient(self, NavigateToPose, "/navigate_to_pose")
        self.create_timer(0.05, self._process_commands)
        self.create_timer(0.25, self._poll_map_save)
        self.create_timer(STATE_PERIOD_SECONDS, self._publish_state)
        self.create_timer(GEOMETRY_PERIOD_SECONDS, self._publish_geometry)
        self.get_logger().info(
            f"L1W remote bridge is listening on loopback for {self._mode}"
        )

    def destroy_node(self) -> bool:
        self._transport.stop()
        return super().destroy_node()

    def _ack(
        self,
        request_id: int,
        accepted: bool,
        reason: str = "",
        **fields: Any,
    ) -> None:
        message: dict[str, Any] = {
            "type": "workflow_ack",
            "request_id": request_id,
            "accepted": accepted,
        }
        if reason:
            message["reason"] = reason
        message.update(fields)
        self._transport.event(message)

    def _on_cloud(self, message: PointCloud2) -> None:
        now = time.monotonic()
        self._cloud_received = now
        # SLAM publishes at roughly 10 Hz, while the handheld preview only needs
        # a few fresh samples per second. Avoid decoding and voxelizing frames
        # that cannot become visible before the next preview update.
        if now - self._last_cloud_sample < PREVIEW_CLOUD_SAMPLE_PERIOD_SECONDS:
            return
        self._last_cloud_sample = now
        points = pointcloud_xyz(message, MAX_LIVE_POINTS)
        self._live_points = points
        if self._mode != "mapping":
            return
        for x, y, z in points:
            key = (
                math.floor(x / MAP_VOXEL_METERS),
                math.floor(y / MAP_VOXEL_METERS),
                math.floor(z / MAP_VOXEL_METERS),
            )
            if len(self._accumulated) >= MAX_ACCUMULATED_VOXELS:
                break
            self._accumulated.setdefault(key, (x, y, z))

    def _on_lidar_input(self, _message: PointCloud2) -> None:
        self._lidar_input_received = time.monotonic()

    def _on_imu_input(self, _message: Imu) -> None:
        self._imu_input_received = time.monotonic()

    def _on_pose(self, message: Odometry) -> None:
        position = message.pose.pose.position
        self._pose = (
            float(position.x),
            float(position.y),
            quaternion_yaw(message.pose.pose.orientation),
        )
        self._pose_received = time.monotonic()

    def _on_path(self, message: NavPath) -> None:
        points = [
            (float(pose.pose.position.x), float(pose.pose.position.y))
            for pose in message.poses
        ]
        self._path = sampled(points, MAX_PATH_POINTS)

    def _on_map(self, message: OccupancyGrid) -> None:
        self._map_received = time.monotonic()
        self._transport.publish("map", encoded_grid(message))

    def _publish_state(self) -> None:
        now = time.monotonic()
        self._transport.publish(
            "state",
            {
                "type": "workflow_state",
                "mode": self._mode,
                "pose_x": round(self._pose[0], 3),
                "pose_y": round(self._pose[1], 3),
                "pose_yaw": round(self._pose[2], 4),
                "pose_age_ms": int((now - self._pose_received) * 1000)
                if self._pose_received
                else -1,
                "cloud_age_ms": int((now - self._cloud_received) * 1000)
                if self._cloud_received
                else -1,
                "lidar_input_age_ms": int((now - self._lidar_input_received) * 1000)
                if self._lidar_input_received
                else -1,
                "imu_input_age_ms": int((now - self._imu_input_received) * 1000)
                if self._imu_input_received
                else -1,
                "map_age_ms": int((now - self._map_received) * 1000)
                if self._map_received
                else -1,
                "live_points": len(self._live_points),
                "map_points": len(self._accumulated),
                "nav_state": self._nav_state,
                "mapping_state": self._mapping_state,
                "saved_map_path": self._saved_map_path,
                "safety_released": self._safety_released,
                "error": self._last_error,
            },
        )

    def _publish_geometry(self) -> None:
        map_points = sampled(list(self._accumulated.values()), MAX_MAP_POINTS)
        self._transport.publish(
            "geometry",
            {
                "type": "workflow_geometry",
                "mode": self._mode,
                "point_stride": 3,
                "live_scan": flatten_xyz(self._live_points),
                "map_points": flatten_xyz(map_points),
                "path": flatten_xy(self._path),
            },
        )

    def _process_commands(self) -> None:
        for _ in range(8):
            try:
                command = self._commands.get_nowait()
            except queue.Empty:
                return
            request_id = int(command.get("request_id", 0))
            operation = str(command.get("operation", ""))
            if operation in {"mapping_start", "mapping_ready", "mapping_save"}:
                states = {"mapping_start": 3, "mapping_ready": 2, "mapping_save": 5}
                self._call_map_state(request_id, states[operation])
            elif operation == "safety_release":
                self._set_safety(request_id, bool(command.get("release", False)))
            elif operation == "navigation_goal":
                self._send_navigation_goal(request_id, command)
            elif operation == "navigation_cancel":
                self._cancel_navigation(request_id)
            else:
                self._ack(request_id, False, "unsupported_workflow_operation")

    def _call_map_state(self, request_id: int, state: int) -> None:
        self._last_error = ""
        if self._mode != "mapping":
            self._ack(request_id, False, "mapping_not_running")
            return
        # The gateway queues mapping_start for the first bridge TCP session.  That
        # session can be established before ROS discovery has found the mapping
        # service, so give startup a bounded readiness window instead of leaving a
        # healthy workflow process permanently in its default STABLE state.
        service_ready = self._map_state_client.service_is_ready()
        if state == 3 and not service_ready:
            service_ready = self._map_state_client.wait_for_service(timeout_sec=5.0)
        if not service_ready:
            self._ack(request_id, False, "slam_service_not_ready")
            return
        if state == 5 and self._pending_map_save is not None:
            self._ack(request_id, False, "mapping_save_in_progress")
            return
        previous_artifacts: dict[str, ArtifactSignature] | None = None
        if state == 3:
            self._mapping_state = "starting"
            self._saved_map_path = ""
        elif state == 5:
            self._mapping_state = "saving"
            previous_artifacts = artifact_signatures(self._map_output_dir)
        request = MapState.Request()
        request.data = state
        future = self._map_state_client.call_async(request)

        def finished(result: Any) -> None:
            try:
                response = result.result()
                accepted = bool(getattr(response, "success", True))
                if accepted:
                    self._last_error = ""
                if not accepted:
                    if state == 5:
                        self._mapping_state = "save_failed"
                    elif state == 3:
                        self._mapping_state = "stopped"
                    self._ack(request_id, False, "slam_rejected")
                elif state == 5 and previous_artifacts is not None:
                    self._pending_map_save = (
                        request_id,
                        time.monotonic() + MAP_SAVE_TIMEOUT_SECONDS,
                        previous_artifacts,
                    )
                else:
                    if state == 3:
                        self._mapping_state = "active"
                    self._ack(request_id, True)
            except Exception as error:  # ROS futures surface transport errors here.
                self._last_error = str(error)
                if state == 5:
                    self._mapping_state = "save_failed"
                elif state == 3:
                    self._mapping_state = "stopped"
                self._ack(request_id, False, "slam_service_failed")

        future.add_done_callback(finished)

    def _poll_map_save(self) -> None:
        pending = self._pending_map_save
        if pending is None:
            return
        request_id, deadline, previous_artifacts = pending
        if completed_map_save(self._map_output_dir, previous_artifacts):
            self._pending_map_save = None
            self._mapping_state = "saved"
            self._saved_map_path = str(self._map_output_dir)
            self._ack(
                request_id,
                True,
                save_path=self._saved_map_path,
            )
            return
        if time.monotonic() >= deadline:
            self._pending_map_save = None
            self._mapping_state = "save_failed"
            self._last_error = "mapping_save_timeout"
            self._ack(request_id, False, "mapping_save_timeout")

    def _set_safety(self, request_id: int, release: bool) -> None:
        self._last_error = ""
        if self._mode != "navigation":
            self._ack(request_id, False, "navigation_not_running")
            return
        if not self._safety_client.service_is_ready():
            self._ack(request_id, False, "safety_service_not_ready")
            return
        request = SetBool.Request()
        request.data = not release
        future = self._safety_client.call_async(request)

        def finished(result: Any) -> None:
            try:
                response = result.result()
                accepted = bool(response.success)
                if accepted:
                    self._last_error = ""
                    self._safety_released = release
                    if not release:
                        self._goal_generation += 1
                        handle = self._goal_handle
                        self._goal_handle = None
                        if handle:
                            try:
                                handle.cancel_goal_async()
                            except Exception:
                                pass
                        self._nav_state = "canceled"
                self._ack(request_id, accepted, "" if accepted else response.message)
            except Exception as error:
                self._last_error = str(error)
                self._ack(request_id, False, "safety_service_failed")

        future.add_done_callback(finished)

    def _send_navigation_goal(self, request_id: int, command: dict[str, Any]) -> None:
        if self._mode != "navigation":
            self._ack(request_id, False, "navigation_not_running")
            return
        if not self._safety_released:
            self._ack(request_id, False, "navigation_safety_locked")
            return
        if not self._nav_client.server_is_ready():
            self._ack(request_id, False, "navigation_action_not_ready")
            return
        try:
            x = float(command["x"])
            y = float(command["y"])
            yaw = float(command.get("yaw", 0.0))
        except (KeyError, TypeError, ValueError):
            self._ack(request_id, False, "invalid_navigation_goal")
            return
        if not all(math.isfinite(value) for value in (x, y, yaw)):
            self._ack(request_id, False, "invalid_navigation_goal")
            return
        self._last_error = ""
        goal = NavigateToPose.Goal()
        goal.pose.header.frame_id = "map"
        goal.pose.header.stamp = self.get_clock().now().to_msg()
        goal.pose.pose.position.x = x
        goal.pose.pose.position.y = y
        goal.pose.pose.orientation.z = math.sin(yaw * 0.5)
        goal.pose.pose.orientation.w = math.cos(yaw * 0.5)
        self._goal_generation += 1
        generation = self._goal_generation
        previous_handle = self._goal_handle
        self._goal_handle = None
        if previous_handle:
            # Latest valid target wins. Result callbacks from this handle are
            # generation-guarded below, so they cannot overwrite the new state.
            try:
                previous_handle.cancel_goal_async()
            except Exception:
                pass
        self._nav_state = "submitting"
        future = self._nav_client.send_goal_async(
            goal,
            feedback_callback=lambda message, current=generation: self._on_nav_feedback(
                message, current
            ),
        )

        def accepted(result: Any) -> None:
            try:
                handle = result.result()
                if generation != self._goal_generation:
                    if handle.accepted:
                        handle.cancel_goal_async()
                    self._ack(request_id, False, "navigation_goal_superseded")
                    return
                if not handle.accepted:
                    self._nav_state = "rejected"
                    self._ack(request_id, False, "navigation_goal_rejected")
                    return
                self._goal_handle = handle
                self._nav_state = "navigating"
                self._last_error = ""
                self._ack(request_id, True)
                handle.get_result_async().add_done_callback(
                    lambda outcome, current=generation, current_handle=handle: (
                        self._on_nav_result(outcome, current, current_handle)
                    )
                )
            except Exception as error:
                if generation != self._goal_generation:
                    return
                self._last_error = str(error)
                self._nav_state = "failed"
                self._ack(request_id, False, "navigation_goal_failed")

        future.add_done_callback(accepted)

    def _on_nav_feedback(self, _message: Any, generation: int) -> None:
        if generation == self._goal_generation:
            self._nav_state = "navigating"

    def _on_nav_result(self, result: Any, generation: int, handle: Any) -> None:
        if generation != self._goal_generation or handle is not self._goal_handle:
            return
        try:
            status = int(result.result().status)
            states = {
                GoalStatus.STATUS_SUCCEEDED: "arrived",
                GoalStatus.STATUS_CANCELED: "canceled",
                GoalStatus.STATUS_ABORTED: "failed",
            }
            self._nav_state = states.get(status, "finished")
            if status != GoalStatus.STATUS_ABORTED:
                self._last_error = ""
        except Exception as error:
            self._last_error = str(error)
            self._nav_state = "failed"
        self._goal_handle = None

    def _cancel_navigation(self, request_id: int) -> None:
        self._last_error = ""
        handle = self._goal_handle
        self._goal_generation += 1
        cancellation_generation = self._goal_generation
        self._goal_handle = None
        if not handle:
            self._nav_state = "canceled"
            self._ack(request_id, True)
            return
        self._nav_state = "canceling"
        future = handle.cancel_goal_async()

        def finished(result: Any) -> None:
            try:
                accepted = bool(result.result().goals_canceling)
                if accepted and cancellation_generation == self._goal_generation:
                    self._nav_state = "canceled"
                    self._last_error = ""
                self._ack(request_id, accepted, "" if accepted else "cancel_rejected")
            except Exception as error:
                if cancellation_generation == self._goal_generation:
                    self._last_error = str(error)
                self._ack(request_id, False, "cancel_failed")

        future.add_done_callback(finished)


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = RemoteWorkflowBridge()
    try:
        rclpy.spin(node)
    finally:
        node.destroy_node()
        rclpy.shutdown()


if __name__ == "__main__":
    main()
