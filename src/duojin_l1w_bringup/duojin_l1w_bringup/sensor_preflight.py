"""Fail mapping startup when LiDAR/IMU timing evidence is unhealthy."""

from __future__ import annotations

import json
import math
import os
import time
from datetime import datetime, timezone
from pathlib import Path

import rclpy
from rclpy.node import Node
from rclpy.qos import qos_profile_sensor_data
from sensor_msgs.msg import Imu
from sensor_msgs.msg import PointCloud2

from .sensor_timing import evaluate_sensor_timing


def stamp_seconds(message: object) -> float:
    return float(message.header.stamp.sec) + 1e-9 * float(
        message.header.stamp.nanosec
    )


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds").replace(
        "+00:00", "Z"
    )


class SensorPreflight(Node):
    def __init__(self) -> None:
        super().__init__("l1w_sensor_preflight")
        self.timeout = float(self.declare_parameter("timeout_sec", 12.0).value)
        self.minimum_lidar_samples = int(
            self.declare_parameter("minimum_lidar_samples", 30).value
        )
        self.minimum_lidar_frequency = float(
            self.declare_parameter(
                "minimum_lidar_frequency_hz", 5.0
            ).value
        )
        self.minimum_imu_frequency = float(
            self.declare_parameter("minimum_imu_frequency_hz", 50.0).value
        )
        self.maximum_pair_offset = float(
            self.declare_parameter(
                "maximum_pair_offset_sec", 0.020
            ).value
        )
        self.maximum_header_age = float(
            self.declare_parameter(
                "maximum_header_age_sec", 0.50
            ).value
        )
        self.minimum_points = int(
            self.declare_parameter(
                "minimum_pointcloud_points", 100
            ).value
        )
        self.report_path = Path(
            str(
                self.declare_parameter(
                    "report_path",
                    "~/.ros/l1w-sensor-preflight.json",
                ).value
            )
        ).expanduser()
        numeric = (
            self.timeout,
            float(self.minimum_lidar_samples),
            self.minimum_lidar_frequency,
            self.minimum_imu_frequency,
            self.maximum_pair_offset,
            self.maximum_header_age,
            float(self.minimum_points),
        )
        if not all(math.isfinite(value) and value > 0.0 for value in numeric):
            raise ValueError("sensor preflight thresholds must be positive")

        self.lidar_stamps: list[float] = []
        self.imu_stamps: list[float] = []
        self.lidar_ages: list[float] = []
        self.imu_ages: list[float] = []
        self.point_counts: list[int] = []
        self.started_at = utc_now()
        self.cloud_subscription = self.create_subscription(
            PointCloud2,
            "/front_lidar",
            self._cloud_callback,
            qos_profile_sensor_data,
        )
        self.imu_subscription = self.create_subscription(
            Imu,
            "/front_lidar/imu",
            self._imu_callback,
            qos_profile_sensor_data,
        )

    def _clock_seconds(self) -> float:
        return self.get_clock().now().nanoseconds * 1e-9

    def _cloud_callback(self, message: PointCloud2) -> None:
        stamp = stamp_seconds(message)
        self.lidar_stamps.append(stamp)
        self.lidar_ages.append(self._clock_seconds() - stamp)
        points = int(message.width) * int(message.height)
        minimum_row = int(message.point_step) * int(message.width)
        expected_payload = int(message.row_step) * int(message.height)
        layout_valid = (
            points > 0
            and message.point_step > 0
            and message.row_step >= minimum_row
            and len(message.data) >= expected_payload
        )
        self.point_counts.append(points if layout_valid else 0)

    def _imu_callback(self, message: Imu) -> None:
        stamp = stamp_seconds(message)
        self.imu_stamps.append(stamp)
        self.imu_ages.append(self._clock_seconds() - stamp)

    def capture(self) -> dict:
        deadline = time.monotonic() + self.timeout
        while rclpy.ok() and time.monotonic() < deadline:
            rclpy.spin_once(self, timeout_sec=0.1)
            enough_lidar = (
                len(self.lidar_stamps) >= self.minimum_lidar_samples
            )
            imu_covers_latest = (
                self.imu_stamps
                and self.lidar_stamps
                and self.imu_stamps[-1] >= self.lidar_stamps[-1]
            )
            if enough_lidar and imu_covers_latest:
                break
        report = evaluate_sensor_timing(
            lidar_stamps=self.lidar_stamps,
            imu_stamps=self.imu_stamps,
            lidar_ages=self.lidar_ages,
            imu_ages=self.imu_ages,
            point_counts=self.point_counts,
            minimum_lidar_samples=self.minimum_lidar_samples,
            minimum_lidar_frequency_hz=self.minimum_lidar_frequency,
            minimum_imu_frequency_hz=self.minimum_imu_frequency,
            maximum_pair_offset_sec=self.maximum_pair_offset,
            maximum_header_age_sec=self.maximum_header_age,
            minimum_pointcloud_points=self.minimum_points,
        )
        report["capture"] = {
            "started_at": self.started_at,
            "finished_at": utc_now(),
            "timeout_sec": self.timeout,
            "report_path": str(self.report_path),
        }
        return report

    def write_report(self, report: dict) -> None:
        self.report_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.report_path.with_name(
            f".{self.report_path.name}.{os.getpid()}.tmp"
        )
        try:
            temporary.write_text(
                json.dumps(report, indent=2, sort_keys=True) + "\n",
                encoding="utf-8",
            )
            os.replace(temporary, self.report_path)
        finally:
            temporary.unlink(missing_ok=True)


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = SensorPreflight()
    result = 1
    try:
        report = node.capture()
        node.write_report(report)
        if report["passed"]:
            node.get_logger().info(
                f"sensor preflight passed; report: {node.report_path}"
            )
            result = 0
        else:
            node.get_logger().error(
                "sensor preflight failed: " + "; ".join(report["failures"])
            )
    finally:
        node.destroy_node()
        rclpy.shutdown()
    raise SystemExit(result)


if __name__ == "__main__":
    main()

