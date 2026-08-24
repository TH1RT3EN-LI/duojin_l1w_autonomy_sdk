"""Command-line interface for DuoJin L1W map bundles."""

from __future__ import annotations

import argparse
import json
import sys
from pathlib import Path
from typing import Sequence

from .bundle import BundleError
from .bundle import approve_bundle
from .bundle import create_bundle
from .bundle import set_active_bundle
from .bundle import validate_bundle


def build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(
        prog="l1w-map-bundle",
        description="Create, verify, approve and activate immutable L1W map bundles.",
    )
    subparsers = parser.add_subparsers(dest="command", required=True)

    create = subparsers.add_parser("create", help="create a draft map bundle")
    create.add_argument("--source", required=True, type=Path)
    create.add_argument("--root", required=True, type=Path)
    create.add_argument("--site", required=True)
    create.add_argument("--map-id")
    create.add_argument("--calibration", required=True, type=Path)
    create.add_argument("--route-graph", type=Path)
    create.add_argument("--keepouts", type=Path)
    create.add_argument("--preview", type=Path)
    create.add_argument("--robot-model", default="DuoJin L1W")
    create.add_argument("--mapping-software", default="robot_slam")
    create.add_argument("--mapping-version", default="0.0.1")
    create.add_argument("--height-min", default=-0.1, type=float)
    create.add_argument("--height-max", default=2.0, type=float)

    validate = subparsers.add_parser("validate", help="validate a map bundle")
    validate.add_argument("bundle", type=Path)
    validate.add_argument("--require-approved", action="store_true")

    approve = subparsers.add_parser("approve", help="approve a validated draft")
    approve.add_argument("bundle", type=Path)
    approve.add_argument("--reviewer", required=True)

    activate = subparsers.add_parser(
        "activate", help="atomically activate an approved map bundle"
    )
    activate.add_argument("bundle", type=Path)
    return parser


def main(argv: Sequence[str] | None = None) -> int:
    parser = build_parser()
    arguments = parser.parse_args(argv)
    try:
        if arguments.command == "create":
            bundle = create_bundle(
                source_directory=arguments.source,
                bundle_root=arguments.root,
                site=arguments.site,
                map_id=arguments.map_id,
                calibration=arguments.calibration,
                robot_model=arguments.robot_model,
                mapping_software=arguments.mapping_software,
                mapping_version=arguments.mapping_version,
                height_min=arguments.height_min,
                height_max=arguments.height_max,
                route_graph=arguments.route_graph,
                keepouts=arguments.keepouts,
                preview=arguments.preview,
            )
            print(bundle)
        elif arguments.command == "validate":
            manifest = validate_bundle(
                arguments.bundle,
                require_approved=arguments.require_approved,
            )
            print(json.dumps(manifest, ensure_ascii=False, indent=2))
        elif arguments.command == "approve":
            manifest = approve_bundle(arguments.bundle, arguments.reviewer)
            print(json.dumps(manifest, ensure_ascii=False, indent=2))
        elif arguments.command == "activate":
            print(set_active_bundle(arguments.bundle))
        else:
            parser.error(f"unsupported command: {arguments.command}")
    except BundleError as error:
        print(f"error: {error}", file=sys.stderr)
        return 2
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
