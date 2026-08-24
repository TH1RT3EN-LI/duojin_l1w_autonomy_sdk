"""Tests for sequential navigation startup-stage handling."""

import pytest

from duojin_l1w_bringup.navigation_startup_gate import _run_stage


def test_stage_accepts_normal_return_and_zero_exit() -> None:
    assert _run_stage(lambda args: None, []) == 0

    def zero_exit(args):
        raise SystemExit(0)

    assert _run_stage(zero_exit, []) == 0


def test_stage_preserves_nonzero_exit() -> None:
    def failed(args):
        raise SystemExit(7)

    assert _run_stage(failed, []) == 7


def test_stage_treats_text_exit_as_failure() -> None:
    def failed(args):
        raise SystemExit("invalid map")

    assert _run_stage(failed, []) == 1


def test_stage_propagates_unexpected_exceptions() -> None:
    def broken(args):
        raise RuntimeError("broken")

    with pytest.raises(RuntimeError, match="broken"):
        _run_stage(broken, [])
