import pytest

from duojin_l1w_bringup.sensor_timing import evaluate_sensor_timing
from duojin_l1w_bringup.sensor_timing import nearest_signed_offsets


def healthy_samples():
    lidar = [1000.0 + index * 0.1 for index in range(30)]
    imu = [1000.0 + index * 0.01 for index in range(300)]
    return lidar, imu


def test_healthy_mapping_inputs_pass() -> None:
    lidar, imu = healthy_samples()
    report = evaluate_sensor_timing(
        lidar_stamps=lidar,
        imu_stamps=imu,
        lidar_ages=[0.02] * len(lidar),
        imu_ages=[0.01] * len(imu),
        point_counts=[2000] * len(lidar),
    )

    assert report["passed"] is True
    assert report["lidar"]["frequency_hz"] == pytest.approx(10.0)
    assert report["imu"]["frequency_hz"] == pytest.approx(100.0)
    assert report["pair_offset_abs_sec"]["p95"] < 1e-9


def test_nearest_pairing_preserves_offset_sign() -> None:
    offsets = nearest_signed_offsets([1.015, 1.025], [1.00, 1.02, 1.04])
    assert offsets == pytest.approx([-0.005, 0.005])


def test_sparse_stale_and_nonmonotonic_inputs_fail_closed() -> None:
    lidar, imu = healthy_samples()
    lidar[10] = lidar[9]
    report = evaluate_sensor_timing(
        lidar_stamps=lidar,
        imu_stamps=imu,
        lidar_ages=[0.8] * len(lidar),
        imu_ages=[0.01] * len(imu),
        point_counts=[50] * len(lidar),
    )

    assert report["passed"] is False
    assert "LiDAR timestamps are duplicate or nonmonotonic" in report["failures"]
    assert "point cloud density or layout is below threshold" in report["failures"]
    assert "LiDAR header age exceeds threshold" in report["failures"]

