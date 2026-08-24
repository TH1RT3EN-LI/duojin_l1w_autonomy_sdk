"""Run approved-map loading and localization readiness as one launch gate."""

from collections.abc import Callable
from typing import Any

from . import localization_preflight, map_loader


def _run_stage(
    stage: Callable[..., Any],
    args: list[str] | None,
) -> int:
    try:
        result = stage(args=args)
    except SystemExit as exit_signal:
        if exit_signal.code is None:
            return 0
        if isinstance(exit_signal.code, int):
            return exit_signal.code
        return 1
    if result is None:
        return 0
    return int(result)


def main(args: list[str] | None = None) -> None:
    map_result = _run_stage(map_loader.main, args)
    if map_result != 0:
        raise SystemExit(map_result)

    localization_result = _run_stage(localization_preflight.main, args)
    raise SystemExit(localization_result)
