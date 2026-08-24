import math

import pytest

from duojin_l1w_bringup.quality_report import QualityAccumulator
from duojin_l1w_bringup.quality_report import quantile
from duojin_l1w_bringup.quality_report import statistics


def test_quantiles_use_linear_interpolation() -> None:
    values = [1.0, 2.0, 3.0, 4.0]
    assert quantile(values, 0.50) == pytest.approx(2.5)
    report = statistics(values)
    assert report["mean"] == pytest.approx(2.5)
    assert report["p25"] == pytest.approx(1.75)
    assert report["p75"] == pytest.approx(3.25)


def test_report_separates_full_limited_and_stopped_samples() -> None:
    accumulator = QualityAccumulator()
    samples = [
        (True, 0.10, 0.80, 3),
        (True, 0.275, 0.65, 3),
        (True, 0.40, 0.80, 3),
        (False, 0.10, 0.80, 3),
        (True, math.nan, 0.80, 3),
    ]
    for converged, error, inlier, status in samples:
        accumulator.add(
            has_converged=converged,
            matching_error=error,
            inlier_fraction=inlier,
            localization_status=status,
        )

    report = accumulator.report()
    assert report["total_samples"] == 5
    assert report["healthy_tracking_samples"] == 3
    assert report["invalid_samples"] == 1
    assert report["matching_error"]["p50"] == pytest.approx(0.275)
    assert report["evaluated_gate"]["sample_classification"] == {
        "full_speed": 1,
        "limited": 1,
        "stopped": 3,
    }


def test_unhealthy_localization_status_is_never_classified_as_drivable() -> None:
    accumulator = QualityAccumulator()
    accumulator.add(
        has_converged=True,
        matching_error=0.05,
        inlier_fraction=0.95,
        localization_status=4,
    )

    report = accumulator.report()
    assert report["healthy_tracking_samples"] == 0
    assert report["evaluated_gate"]["sample_classification"]["stopped"] == 1

