"""Deterministic localization-quality statistics without ROS dependencies."""

from __future__ import annotations

import math
from collections import Counter
from typing import Any


QUANTILES = (0.01, 0.05, 0.10, 0.25, 0.50, 0.75, 0.90, 0.95, 0.99)


def quantile(sorted_values: list[float], probability: float) -> float:
    if not sorted_values:
        raise ValueError("cannot calculate a quantile without samples")
    position = (len(sorted_values) - 1) * probability
    lower = math.floor(position)
    upper = math.ceil(position)
    if lower == upper:
        return sorted_values[lower]
    weight = position - lower
    return (
        sorted_values[lower] * (1.0 - weight)
        + sorted_values[upper] * weight
    )


def statistics(values: list[float]) -> dict[str, Any]:
    if not values:
        return {"count": 0}
    ordered = sorted(values)
    output: dict[str, Any] = {
        "count": len(ordered),
        "minimum": ordered[0],
        "maximum": ordered[-1],
        "mean": math.fsum(ordered) / len(ordered),
    }
    for probability in QUANTILES:
        output[f"p{round(probability * 100):02d}"] = quantile(
            ordered, probability
        )
    return output


class QualityAccumulator:
    def __init__(
        self,
        *,
        matching_error_full_speed: float = 0.20,
        matching_error_stop: float = 0.35,
        inlier_fraction_stop: float = 0.55,
        inlier_fraction_full_speed: float = 0.75,
    ) -> None:
        if (
            matching_error_full_speed < 0.0
            or matching_error_stop <= matching_error_full_speed
            or inlier_fraction_stop < 0.0
            or inlier_fraction_full_speed > 1.0
            or inlier_fraction_full_speed <= inlier_fraction_stop
        ):
            raise ValueError("quality thresholds are not ordered")
        self.error_full = matching_error_full_speed
        self.error_stop = matching_error_stop
        self.inlier_stop = inlier_fraction_stop
        self.inlier_full = inlier_fraction_full_speed
        self.total_samples = 0
        self.converged_samples = 0
        self.invalid_samples = 0
        self.status_counts: Counter[int] = Counter()
        self.tracking_errors: list[float] = []
        self.tracking_inliers: list[float] = []
        self.gate_counts: Counter[str] = Counter()

    @staticmethod
    def _descending_scale(value: float, full: float, stop: float) -> float:
        if value <= full:
            return 1.0
        if value >= stop:
            return 0.0
        return (stop - value) / (stop - full)

    @staticmethod
    def _increasing_scale(value: float, stop: float, full: float) -> float:
        if value <= stop:
            return 0.0
        if value >= full:
            return 1.0
        return (value - stop) / (full - stop)

    def add(
        self,
        *,
        has_converged: bool,
        matching_error: float,
        inlier_fraction: float,
        localization_status: int,
    ) -> None:
        self.total_samples += 1
        self.status_counts[int(localization_status)] += 1
        if has_converged:
            self.converged_samples += 1
        valid = (
            math.isfinite(matching_error)
            and matching_error >= 0.0
            and math.isfinite(inlier_fraction)
            and 0.0 <= inlier_fraction <= 1.0
        )
        if not valid:
            self.invalid_samples += 1
            self.gate_counts["stopped"] += 1
            return

        tracking = has_converged and localization_status in {2, 3}
        if tracking:
            self.tracking_errors.append(matching_error)
            self.tracking_inliers.append(inlier_fraction)
        if not tracking:
            self.gate_counts["stopped"] += 1
            return

        scale = min(
            self._descending_scale(
                matching_error, self.error_full, self.error_stop
            ),
            self._increasing_scale(
                inlier_fraction, self.inlier_stop, self.inlier_full
            ),
        )
        if scale <= 0.0:
            self.gate_counts["stopped"] += 1
        elif scale >= 0.999:
            self.gate_counts["full_speed"] += 1
        else:
            self.gate_counts["limited"] += 1

    def report(self) -> dict[str, Any]:
        gate_counts = {
            name: self.gate_counts.get(name, 0)
            for name in ("full_speed", "limited", "stopped")
        }
        return {
            "schema_version": 1,
            "total_samples": self.total_samples,
            "converged_samples": self.converged_samples,
            "invalid_samples": self.invalid_samples,
            "localization_status_counts": {
                str(status): count
                for status, count in sorted(self.status_counts.items())
            },
            "healthy_tracking_samples": len(self.tracking_errors),
            "matching_error": statistics(self.tracking_errors),
            "inlier_fraction": statistics(self.tracking_inliers),
            "evaluated_gate": {
                "thresholds": {
                    "matching_error_full_speed": self.error_full,
                    "matching_error_stop": self.error_stop,
                    "inlier_fraction_stop": self.inlier_stop,
                    "inlier_fraction_full_speed": self.inlier_full,
                },
                "sample_classification": gate_counts,
            },
            "interpretation": (
                "Observed distributions only; do not treat quantiles as "
                "validated safety thresholds without representative failure "
                "and recovery trials."
            ),
        }

