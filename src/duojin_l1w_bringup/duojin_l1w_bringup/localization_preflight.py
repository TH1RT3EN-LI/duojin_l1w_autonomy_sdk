"""Wait for stable localization quality before navigation activation."""

import json
import math
import sys
import time

from localization.msg import ScanMatchingStatus
import rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from rclpy.time import Time

from .localization_readiness import (
    LocalizationReadinessPolicy,
    LocalizationReadinessTracker,
)


class LocalizationPreflight(Node):
    def __init__(self) -> None:
        super().__init__("l1w_localization_preflight")
        timeout = self.declare_parameter("timeout", 60.0).value
        policy = LocalizationReadinessPolicy(
            maximum_matching_error=self.declare_parameter(
                "maximum_matching_error", 0.20
            ).value,
            minimum_inlier_fraction=self.declare_parameter(
                "minimum_inlier_fraction", 0.75
            ).value,
            maximum_message_age=self.declare_parameter(
                "maximum_message_age", 0.25
            ).value,
            required_consecutive_samples=self.declare_parameter(
                "required_consecutive_samples", 10
            ).value,
        )
        if not math.isfinite(timeout) or timeout <= 0.0:
            raise ValueError("timeout must be finite and positive")

        self.timeout = float(timeout)
        self.tracker = LocalizationReadinessTracker(policy)
        self.started = time.monotonic()
        self.exit_code = 1
        self.finished = False
        self.subscription = self.create_subscription(
            ScanMatchingStatus,
            "/localization/status",
            self._status_callback,
            qos_profile_sensor_data,
        )
        self.timer = self.create_timer(0.1, self._check_timeout)

    def _finish(self, exit_code: int) -> None:
        if self.finished:
            return
        self.finished = True
        self.exit_code = exit_code
        payload = self.tracker.report()
        payload["elapsed_seconds"] = time.monotonic() - self.started
        payload["result"] = "ready" if exit_code == 0 else "timeout"
        stream = sys.stdout if exit_code == 0 else sys.stderr
        print(json.dumps(payload, sort_keys=True), file=stream, flush=True)
        rclpy.shutdown()

    def _status_callback(self, message: ScanMatchingStatus) -> None:
        stamp = Time.from_msg(message.header.stamp)
        message_age = (self.get_clock().now() - stamp).nanoseconds / 1.0e9
        if self.tracker.observe(
            has_converged=message.has_converged,
            matching_error=float(message.matching_error),
            inlier_fraction=float(message.inlier_fraction),
            message_age=message_age,
        ):
            self._finish(0)

    def _check_timeout(self) -> None:
        if time.monotonic() - self.started >= self.timeout:
            self._finish(1)


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node: LocalizationPreflight | None = None
    exit_code = 1
    try:
        node = LocalizationPreflight()
        rclpy.spin(node)
        exit_code = node.exit_code
    finally:
        if node is not None:
            node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()
    raise SystemExit(exit_code)
