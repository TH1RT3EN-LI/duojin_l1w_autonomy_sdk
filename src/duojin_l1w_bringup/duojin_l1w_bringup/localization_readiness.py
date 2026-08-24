"""Pure localization-readiness policy used by the navigation startup gate."""

from dataclasses import dataclass
import math
from typing import Any


@dataclass(frozen=True)
class LocalizationReadinessPolicy:
    maximum_matching_error: float = 0.20
    minimum_inlier_fraction: float = 0.75
    maximum_message_age: float = 0.25
    required_consecutive_samples: int = 10

    def __post_init__(self) -> None:
        if (
            not math.isfinite(self.maximum_matching_error)
            or self.maximum_matching_error <= 0.0
        ):
            raise ValueError("maximum_matching_error must be finite and positive")
        if (
            not math.isfinite(self.minimum_inlier_fraction)
            or not 0.0 < self.minimum_inlier_fraction <= 1.0
        ):
            raise ValueError(
                "minimum_inlier_fraction must be finite and in (0, 1]"
            )
        if (
            not math.isfinite(self.maximum_message_age)
            or self.maximum_message_age <= 0.0
        ):
            raise ValueError("maximum_message_age must be finite and positive")
        if self.required_consecutive_samples <= 0:
            raise ValueError("required_consecutive_samples must be positive")


class LocalizationReadinessTracker:
    """Require a stable run of fresh, converged scan-matching samples."""

    def __init__(self, policy: LocalizationReadinessPolicy) -> None:
        self.policy = policy
        self.samples = 0
        self.consecutive_good_samples = 0
        self.maximum_good_streak = 0
        self.last_sample: dict[str, Any] | None = None

    @property
    def ready(self) -> bool:
        return (
            self.consecutive_good_samples
            >= self.policy.required_consecutive_samples
        )

    def observe(
        self,
        *,
        has_converged: bool,
        matching_error: float,
        inlier_fraction: float,
        message_age: float,
    ) -> bool:
        self.samples += 1
        finite = all(
            math.isfinite(value)
            for value in (matching_error, inlier_fraction, message_age)
        )
        good = (
            bool(has_converged)
            and finite
            and 0.0 <= message_age <= self.policy.maximum_message_age
            and matching_error <= self.policy.maximum_matching_error
            and inlier_fraction >= self.policy.minimum_inlier_fraction
        )
        if good:
            self.consecutive_good_samples += 1
            self.maximum_good_streak = max(
                self.maximum_good_streak, self.consecutive_good_samples
            )
        else:
            self.consecutive_good_samples = 0
        self.last_sample = {
            "has_converged": bool(has_converged),
            "matching_error": matching_error,
            "inlier_fraction": inlier_fraction,
            "message_age": message_age,
            "accepted": good,
        }
        return self.ready

    def report(self) -> dict[str, Any]:
        return {
            "ready": self.ready,
            "samples": self.samples,
            "consecutive_good_samples": self.consecutive_good_samples,
            "maximum_good_streak": self.maximum_good_streak,
            "required_consecutive_samples": (
                self.policy.required_consecutive_samples
            ),
            "maximum_matching_error": self.policy.maximum_matching_error,
            "minimum_inlier_fraction": self.policy.minimum_inlier_fraction,
            "maximum_message_age": self.policy.maximum_message_age,
            "last_sample": self.last_sample,
        }
