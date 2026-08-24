"""Load an approved PCD into vendor localization and wait for tracking."""

from __future__ import annotations

import math
import sys
import time
from pathlib import Path

import rclpy
from rclpy.node import Node
from robots_dog_msgs.msg import Localization
from robots_dog_msgs.srv import LoadMap
from robots_dog_msgs.srv import LocalizationState


class MapLoader(Node):
    def __init__(self) -> None:
        super().__init__("l1w_map_loader")
        self.pcd_path = str(self.declare_parameter("pcd_path", "").value)
        self.service_timeout = float(
            self.declare_parameter("service_timeout", 30.0).value
        )
        self.response_timeout = float(
            self.declare_parameter("response_timeout", 90.0).value
        )
        self.tracking_timeout = float(
            self.declare_parameter("tracking_timeout", 60.0).value
        )
        self.load_service = str(
            self.declare_parameter(
                "load_map_service", "/load_map_service"
            ).value
        )
        self.state_service = str(
            self.declare_parameter(
                "localization_state_service",
                "/localization_state/service",
            ).value
        )
        self.status_topic = str(
            self.declare_parameter(
                "localization_status_topic", "/localization_info"
            ).value
        )
        self.localization_status = 0
        self.status_subscription = self.create_subscription(
            Localization,
            self.status_topic,
            self._status_callback,
            10,
        )
        self.load_client = self.create_client(LoadMap, self.load_service)
        self.state_client = self.create_client(
            LocalizationState, self.state_service
        )

    def _status_callback(self, message: Localization) -> None:
        self.localization_status = int(message.status)

    def _validate_parameters(self) -> Path:
        pcd_path = Path(self.pcd_path).expanduser()
        if not pcd_path.is_absolute():
            raise RuntimeError("pcd_path must be an absolute path")
        pcd_path = pcd_path.resolve()
        if not pcd_path.is_file():
            raise RuntimeError(f"PCD does not exist: {pcd_path}")
        for name, value in (
            ("service_timeout", self.service_timeout),
            ("response_timeout", self.response_timeout),
            ("tracking_timeout", self.tracking_timeout),
        ):
            if not math.isfinite(value) or value <= 0.0:
                raise RuntimeError(f"{name} must be finite and positive")
        return pcd_path

    def _wait_for_service(self, client: object, service_name: str) -> None:
        deadline = time.monotonic() + self.service_timeout
        while rclpy.ok() and time.monotonic() < deadline:
            remaining = deadline - time.monotonic()
            if client.wait_for_service(timeout_sec=min(1.0, remaining)):
                return
        raise RuntimeError(f"service unavailable: {service_name}")

    def _call(self, client: object, request: object, label: str) -> object:
        future = client.call_async(request)
        rclpy.spin_until_future_complete(
            self, future, timeout_sec=self.response_timeout
        )
        if not future.done():
            raise RuntimeError(f"{label} response timed out")
        exception = future.exception()
        if exception is not None:
            raise RuntimeError(f"{label} call failed: {exception}")
        response = future.result()
        if response is None or not response.success:
            message = "no response" if response is None else response.message
            raise RuntimeError(f"{label} was rejected: {message}")
        return response

    def run(self) -> None:
        pcd_path = self._validate_parameters()
        self._wait_for_service(self.load_client, self.load_service)
        self._wait_for_service(self.state_client, self.state_service)

        load_request = LoadMap.Request()
        load_request.pcd_path = str(pcd_path)
        response = self._call(self.load_client, load_request, "map load")
        self.get_logger().info(response.message)

        state_request = LocalizationState.Request()
        state_request.data = 2
        response = self._call(
            self.state_client, state_request, "localization READY transition"
        )
        self.get_logger().info(response.message)

        deadline = time.monotonic() + self.tracking_timeout
        while rclpy.ok() and time.monotonic() < deadline:
            rclpy.spin_once(self, timeout_sec=0.2)
            if self.localization_status in {2, 3}:
                self.get_logger().info(
                    f"localization tracking with status {self.localization_status}"
                )
                return
            if self.localization_status == 4:
                raise RuntimeError("localization reported LOST while initializing")
        raise RuntimeError(
            "localization did not enter initialized/tracking state before timeout"
        )


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = MapLoader()
    result = 0
    try:
        node.run()
    except Exception as error:
        node.get_logger().error(str(error))
        result = 1
    finally:
        node.destroy_node()
        rclpy.shutdown()
    raise SystemExit(result)


if __name__ == "__main__":
    main(sys.argv)

