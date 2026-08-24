"""Record localization scan-matching distributions to an atomic JSON report."""

from __future__ import annotations

import json
import math
import os
import time
from datetime import datetime, timezone
from pathlib import Path

import rclpy
from localization.msg import ScanMatchingStatus
from rclpy.node import Node
from robots_dog_msgs.msg import Localization

from .quality_report import QualityAccumulator


def utc_now() -> str:
    return datetime.now(timezone.utc).isoformat(timespec="seconds").replace(
        "+00:00", "Z"
    )


class QualityRecorder(Node):
    def __init__(self) -> None:
        super().__init__("l1w_localization_quality_recorder")
        self.output_path = Path(
            str(
                self.declare_parameter(
                    "output_path",
                    "~/.ros/l1w-localization-quality.json",
                ).value
            )
        ).expanduser()
        self.duration = float(
            self.declare_parameter("duration_sec", 0.0).value
        )
        self.report_period = float(
            self.declare_parameter("report_period_sec", 10.0).value
        )
        if (
            not math.isfinite(self.duration)
            or self.duration < 0.0
            or not math.isfinite(self.report_period)
            or self.report_period <= 0.0
        ):
            raise ValueError("duration/report period parameters are invalid")

        self.accumulator = QualityAccumulator(
            matching_error_full_speed=float(
                self.declare_parameter(
                    "matching_error_full_speed", 0.20
                ).value
            ),
            matching_error_stop=float(
                self.declare_parameter("matching_error_stop", 0.35).value
            ),
            inlier_fraction_stop=float(
                self.declare_parameter("inlier_fraction_stop", 0.55).value
            ),
            inlier_fraction_full_speed=float(
                self.declare_parameter(
                    "inlier_fraction_full_speed", 0.75
                ).value
            ),
        )
        self.localization_status = 0
        self.started_at = utc_now()
        self.started_monotonic = time.monotonic()
        self.status_subscription = self.create_subscription(
            Localization,
            "/localization_info",
            self._status_callback,
            10,
        )
        self.matching_subscription = self.create_subscription(
            ScanMatchingStatus,
            "/localization/scan_matching_status",
            self._matching_callback,
            10,
        )
        self.report_timer = self.create_timer(
            self.report_period, self._log_progress
        )
        self.completion_timer = (
            self.create_timer(self.duration, self._complete)
            if self.duration > 0.0
            else None
        )

    def _status_callback(self, message: Localization) -> None:
        self.localization_status = int(message.status)

    def _matching_callback(self, message: ScanMatchingStatus) -> None:
        self.accumulator.add(
            has_converged=bool(message.has_converged),
            matching_error=float(message.matching_error),
            inlier_fraction=float(message.inlier_fraction),
            localization_status=self.localization_status,
        )

    def _log_progress(self) -> None:
        report = self.accumulator.report()
        self.get_logger().info(
            "quality samples=%d tracking=%d invalid=%d"
            % (
                report["total_samples"],
                report["healthy_tracking_samples"],
                report["invalid_samples"],
            )
        )

    def _complete(self) -> None:
        self.get_logger().info("requested capture duration completed")
        rclpy.shutdown()

    def write_report(self) -> Path:
        report = self.accumulator.report()
        report["capture"] = {
            "started_at": self.started_at,
            "finished_at": utc_now(),
            "elapsed_sec": time.monotonic() - self.started_monotonic,
            "output_path": str(self.output_path),
        }
        self.output_path.parent.mkdir(parents=True, exist_ok=True)
        temporary = self.output_path.with_name(
            f".{self.output_path.name}.{os.getpid()}.tmp"
        )
        try:
            temporary.write_text(
                json.dumps(
                    report,
                    ensure_ascii=False,
                    indent=2,
                    sort_keys=True,
                )
                + "\n",
                encoding="utf-8",
            )
            os.replace(temporary, self.output_path)
        finally:
            temporary.unlink(missing_ok=True)
        return self.output_path


def main(args: list[str] | None = None) -> None:
    rclpy.init(args=args)
    node = QualityRecorder()
    try:
        rclpy.spin(node)
    except KeyboardInterrupt:
        pass
    finally:
        output_path = node.write_report()
        node.get_logger().info(f"quality report written to {output_path}")
        node.destroy_node()
        if rclpy.ok():
            rclpy.shutdown()


if __name__ == "__main__":
    main()

