"""Pure LiDAR/IMU timing and density evaluation for mapping preflight."""

from __future__ import annotations

import bisect
from typing import Any

from .quality_report import statistics


def nonmonotonic_count(values: list[float]) -> int:
    return sum(
        current <= previous
        for previous, current in zip(values, values[1:])
    )


def nearest_signed_offsets(
    reference_stamps: list[float],
    candidate_stamps: list[float],
) -> list[float]:
    ordered = sorted(candidate_stamps)
    offsets: list[float] = []
    for reference in reference_stamps:
        index = bisect.bisect_left(ordered, reference)
        candidates = []
        if index < len(ordered):
            candidates.append(ordered[index])
        if index > 0:
            candidates.append(ordered[index - 1])
        if candidates:
            nearest = min(candidates, key=lambda value: abs(reference - value))
            offsets.append(reference - nearest)
    return offsets


def frequency(stamps: list[float]) -> float:
    intervals = [
        current - previous
        for previous, current in zip(stamps, stamps[1:])
        if current > previous
    ]
    if not intervals:
        return 0.0
    ordered = sorted(intervals)
    middle = len(ordered) // 2
    if len(ordered) % 2:
        median = ordered[middle]
    else:
        median = 0.5 * (ordered[middle - 1] + ordered[middle])
    return 0.0 if median <= 0.0 else 1.0 / median


def evaluate_sensor_timing(
    *,
    lidar_stamps: list[float],
    imu_stamps: list[float],
    lidar_ages: list[float],
    imu_ages: list[float],
    point_counts: list[int],
    minimum_lidar_samples: int = 30,
    minimum_lidar_frequency_hz: float = 5.0,
    minimum_imu_frequency_hz: float = 50.0,
    maximum_pair_offset_sec: float = 0.020,
    maximum_header_age_sec: float = 0.50,
    minimum_pointcloud_points: int = 100,
) -> dict[str, Any]:
    failures: list[str] = []
    lidar_frequency = frequency(lidar_stamps)
    imu_frequency = frequency(imu_stamps)
    lidar_nonmonotonic = nonmonotonic_count(lidar_stamps)
    imu_nonmonotonic = nonmonotonic_count(imu_stamps)
    pair_offsets = nearest_signed_offsets(lidar_stamps, imu_stamps)
    pair_absolute = [abs(value) for value in pair_offsets]
    lidar_age_absolute = [abs(value) for value in lidar_ages]
    imu_age_absolute = [abs(value) for value in imu_ages]

    if len(lidar_stamps) < minimum_lidar_samples:
        failures.append("insufficient LiDAR samples")
    if len(imu_stamps) < 2:
        failures.append("insufficient IMU samples")
    if lidar_nonmonotonic:
        failures.append("LiDAR timestamps are duplicate or nonmonotonic")
    if imu_nonmonotonic:
        failures.append("IMU timestamps are duplicate or nonmonotonic")
    if lidar_frequency < minimum_lidar_frequency_hz:
        failures.append("LiDAR frequency is below threshold")
    if imu_frequency < minimum_imu_frequency_hz:
        failures.append("IMU frequency is below threshold")
    if not point_counts or min(point_counts) < minimum_pointcloud_points:
        failures.append("point cloud density or layout is below threshold")

    pair_report = statistics(pair_absolute)
    if not pair_absolute or pair_report["p95"] > maximum_pair_offset_sec:
        failures.append("LiDAR/IMU timestamp pairing exceeds threshold")
    lidar_age_report = statistics(lidar_age_absolute)
    imu_age_report = statistics(imu_age_absolute)
    if not lidar_age_absolute or lidar_age_report["p95"] > maximum_header_age_sec:
        failures.append("LiDAR header age exceeds threshold")
    if not imu_age_absolute or imu_age_report["p95"] > maximum_header_age_sec:
        failures.append("IMU header age exceeds threshold")

    return {
        "schema_version": 1,
        "passed": not failures,
        "failures": failures,
        "thresholds": {
            "minimum_lidar_samples": minimum_lidar_samples,
            "minimum_lidar_frequency_hz": minimum_lidar_frequency_hz,
            "minimum_imu_frequency_hz": minimum_imu_frequency_hz,
            "maximum_pair_offset_sec": maximum_pair_offset_sec,
            "maximum_header_age_sec": maximum_header_age_sec,
            "minimum_pointcloud_points": minimum_pointcloud_points,
        },
        "lidar": {
            "samples": len(lidar_stamps),
            "frequency_hz": lidar_frequency,
            "nonmonotonic_timestamps": lidar_nonmonotonic,
            "header_age_abs_sec": lidar_age_report,
            "point_count": statistics(
                [float(value) for value in point_counts]
            ),
        },
        "imu": {
            "samples": len(imu_stamps),
            "frequency_hz": imu_frequency,
            "nonmonotonic_timestamps": imu_nonmonotonic,
            "header_age_abs_sec": imu_age_report,
        },
        "lidar_minus_nearest_imu_sec": statistics(pair_offsets),
        "pair_offset_abs_sec": pair_report,
    }

