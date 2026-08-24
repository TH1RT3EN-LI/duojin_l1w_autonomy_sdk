"""Tests for the fail-closed localization startup policy."""

import math

import pytest

from duojin_l1w_bringup.localization_readiness import (
    LocalizationReadinessPolicy,
    LocalizationReadinessTracker,
)


def test_requires_consecutive_full_quality_samples() -> None:
    tracker = LocalizationReadinessTracker(
        LocalizationReadinessPolicy(required_consecutive_samples=3)
    )

    assert not tracker.observe(
        has_converged=True,
        matching_error=0.10,
        inlier_fraction=0.90,
        message_age=0.05,
    )
    assert not tracker.observe(
        has_converged=True,
        matching_error=0.15,
        inlier_fraction=0.80,
        message_age=0.05,
    )
    assert tracker.observe(
        has_converged=True,
        matching_error=0.20,
        inlier_fraction=0.75,
        message_age=0.25,
    )


@pytest.mark.parametrize(
    ("has_converged", "matching_error", "inlier_fraction", "message_age"),
    [
        (False, 0.10, 0.90, 0.05),
        (True, 0.21, 0.90, 0.05),
        (True, 0.10, 0.74, 0.05),
        (True, 0.10, 0.90, 0.26),
        (True, math.nan, 0.90, 0.05),
    ],
)
def test_bad_sample_resets_the_stability_streak(
    has_converged: bool,
    matching_error: float,
    inlier_fraction: float,
    message_age: float,
) -> None:
    tracker = LocalizationReadinessTracker(
        LocalizationReadinessPolicy(required_consecutive_samples=2)
    )
    tracker.observe(
        has_converged=True,
        matching_error=0.10,
        inlier_fraction=0.90,
        message_age=0.05,
    )

    assert not tracker.observe(
        has_converged=has_converged,
        matching_error=matching_error,
        inlier_fraction=inlier_fraction,
        message_age=message_age,
    )
    assert tracker.consecutive_good_samples == 0


def test_policy_rejects_invalid_thresholds() -> None:
    with pytest.raises(ValueError):
        LocalizationReadinessPolicy(minimum_inlier_fraction=1.1)
    with pytest.raises(ValueError):
        LocalizationReadinessPolicy(required_consecutive_samples=0)
