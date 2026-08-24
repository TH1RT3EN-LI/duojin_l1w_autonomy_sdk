"""Create and validate immutable DuoJin L1W map bundles."""

from __future__ import annotations

import hashlib
import json
import math
import os
import re
import shutil
import struct
import tempfile
from datetime import datetime, timezone
from pathlib import Path
from typing import Any, Iterable

import yaml


SCHEMA_VERSION = 1
SAFE_NAME = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._-]{0,127}$")
REQUIRED_ARTIFACTS = {
    "localization_pcd",
    "navigation_yaml",
    "navigation_pgm",
    "sensor_calibration",
    "route_graph",
    "keepouts",
}
CANONICAL_ARTIFACT_PATHS = {
    "localization_pcd": "localization/map.pcd",
    "navigation_yaml": "navigation/map.yaml",
    "navigation_pgm": "navigation/map.pgm",
    "sensor_calibration": "calibration/sensors.yaml",
    "route_graph": "routes/route_graph.geojson",
    "keepouts": "keepouts/keepout_zones.geojson",
}
LOCALIZATION_VOXEL_SIZE_M = 0.3
MINIMUM_LOCALIZATION_VOXELS = 1000


class BundleError(RuntimeError):
    """Raised when a map bundle cannot be created or validated."""


def utc_now() -> datetime:
    return datetime.now(timezone.utc)


def format_utc(value: datetime) -> str:
    return value.astimezone(timezone.utc).isoformat(timespec="seconds").replace(
        "+00:00", "Z"
    )


def default_map_id(now: datetime | None = None) -> str:
    value = now or utc_now()
    return value.astimezone(timezone.utc).strftime("%Y%m%dT%H%M%SZ")


def validate_name(value: str, label: str) -> str:
    if not SAFE_NAME.fullmatch(value):
        raise BundleError(
            f"{label} must match {SAFE_NAME.pattern!r}; received {value!r}"
        )
    return value


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(chunk)
    return digest.hexdigest()


def load_yaml(path: Path) -> dict[str, Any]:
    try:
        value = yaml.safe_load(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, yaml.YAMLError) as error:
        raise BundleError(f"cannot read YAML {path}: {error}") from error
    if not isinstance(value, dict):
        raise BundleError(f"YAML root must be a mapping: {path}")
    return value


def write_yaml(path: Path, value: dict[str, Any]) -> None:
    path.write_text(
        yaml.safe_dump(value, allow_unicode=True, sort_keys=False),
        encoding="utf-8",
    )


def write_yaml_atomic(path: Path, value: dict[str, Any]) -> None:
    temporary = path.with_name(f".{path.name}.{os.getpid()}.tmp")
    try:
        write_yaml(temporary, value)
        os.replace(temporary, path)
    finally:
        temporary.unlink(missing_ok=True)


def _pgm_token(data: bytes, offset: int) -> tuple[bytes | None, int]:
    whitespace = b" \t\r\n\f\v"
    while offset < len(data):
        if data[offset] in whitespace:
            offset += 1
        elif data[offset] == ord("#"):
            newline = data.find(b"\n", offset)
            offset = len(data) if newline < 0 else newline + 1
        else:
            break
    if offset >= len(data):
        return None, offset
    start = offset
    while (
        offset < len(data)
        and data[offset] not in whitespace
        and data[offset] != ord("#")
    ):
        offset += 1
    return data[start:offset], offset


def read_pgm(path: Path) -> tuple[int, int, int, bytes | list[int]]:
    try:
        data = path.read_bytes()
    except OSError as error:
        raise BundleError(f"cannot read PGM {path}: {error}") from error

    tokens: list[bytes] = []
    offset = 0
    for _ in range(4):
        token, offset = _pgm_token(data, offset)
        if token is None:
            break
        tokens.append(token)
    if len(tokens) != 4 or tokens[0] not in {b"P2", b"P5"}:
        raise BundleError(f"unsupported or malformed PGM header: {path}")
    try:
        width = int(tokens[1])
        height = int(tokens[2])
        maximum = int(tokens[3])
    except ValueError as error:
        raise BundleError(f"malformed PGM dimensions: {path}") from error
    if width <= 0 or height <= 0 or maximum != 255:
        raise BundleError(f"invalid PGM dimensions or range: {path}")

    expected = width * height
    if tokens[0] == b"P5":
        if offset >= len(data) or data[offset] not in b" \t\r\n\f\v":
            raise BundleError(f"PGM header has no payload separator: {path}")
        if data[offset : offset + 2] == b"\r\n":
            offset += 2
        else:
            offset += 1
        pixels: bytes | list[int] = data[offset:]
        if len(pixels) != expected:
            raise BundleError(
                f"PGM payload size {len(pixels)} does not match "
                f"{width}x{height}: {path}"
            )
    else:
        values: list[int] = []
        while True:
            token, offset = _pgm_token(data, offset)
            if token is None:
                break
            try:
                value = int(token)
            except ValueError as error:
                raise BundleError(f"PGM contains a non-numeric pixel: {path}") from error
            if value < 0 or value > maximum:
                raise BundleError(f"PGM pixel is outside 0..{maximum}: {path}")
            values.append(value)
        if len(values) != expected:
            raise BundleError(
                f"PGM pixel count {len(values)} does not match "
                f"{width}x{height}: {path}"
            )
        pixels = values
    return width, height, maximum, pixels


def validate_pcd(path: Path) -> dict[str, Any]:
    header: dict[str, list[str]] = {}
    payload_offset = 0
    try:
        with path.open("rb") as stream:
            for _ in range(128):
                line = stream.readline()
                if not line:
                    break
                try:
                    text = line.decode("ascii").strip()
                except UnicodeDecodeError as error:
                    raise BundleError(f"PCD header is not ASCII: {path}") from error
                if not text or text.startswith("#"):
                    continue
                parts = text.split()
                key = parts[0].upper()
                header[key] = parts[1:]
                if key == "DATA":
                    payload_offset = stream.tell()
                    break
    except OSError as error:
        raise BundleError(f"cannot read PCD {path}: {error}") from error

    required = {"FIELDS", "SIZE", "TYPE", "WIDTH", "HEIGHT", "POINTS", "DATA"}
    missing = required.difference(header)
    if missing:
        raise BundleError(f"PCD header is missing fields {sorted(missing)}: {path}")
    if not {"x", "y", "z"}.issubset(set(header["FIELDS"])):
        raise BundleError(f"PCD must contain x, y and z fields: {path}")
    try:
        fields = header["FIELDS"]
        sizes = [int(value) for value in header["SIZE"]]
        types = [value.upper() for value in header["TYPE"]]
        counts = [
            int(value)
            for value in header.get("COUNT", ["1"] * len(fields))
        ]
        width = int(header["WIDTH"][0])
        height = int(header["HEIGHT"][0])
        points = int(header["POINTS"][0])
    except (IndexError, ValueError) as error:
        raise BundleError(f"PCD schema or dimensions are invalid: {path}") from error
    if not (
        len(fields) == len(sizes) == len(types) == len(counts)
        and all(size > 0 for size in sizes)
        and all(count > 0 for count in counts)
    ):
        raise BundleError(f"PCD field schema is inconsistent: {path}")
    if width <= 0 or height <= 0 or points <= 0 or width * height != points:
        raise BundleError(f"PCD point count and dimensions are inconsistent: {path}")

    data_encoding = header["DATA"][0].lower() if len(header["DATA"]) == 1 else ""
    if data_encoding not in {"ascii", "binary"}:
        raise BundleError(
            f"PCD DATA encoding must be ascii or binary for deterministic "
            f"localization validation: {path}"
        )

    byte_offsets: list[int] = []
    token_offsets: list[int] = []
    byte_offset = 0
    token_offset = 0
    for size, count in zip(sizes, counts):
        byte_offsets.append(byte_offset)
        token_offsets.append(token_offset)
        byte_offset += size * count
        token_offset += count
    point_step = byte_offset
    coordinate_fields: list[tuple[int, int, str, int]] = []
    for coordinate in ("x", "y", "z"):
        index = fields.index(coordinate)
        if counts[index] != 1 or types[index] != "F" or sizes[index] not in {4, 8}:
            raise BundleError(
                f"PCD {coordinate} must be one float32/float64 value: {path}"
            )
        coordinate_fields.append(
            (
                byte_offsets[index],
                token_offsets[index],
                "<f" if sizes[index] == 4 else "<d",
                sizes[index],
            )
        )

    voxels: set[tuple[int, int, int]] = set()
    finite_points = 0
    bounds_min = [math.inf, math.inf, math.inf]
    bounds_max = [-math.inf, -math.inf, -math.inf]

    def record_voxel(x: float, y: float, z: float) -> None:
        nonlocal finite_points
        if not all(math.isfinite(value) for value in (x, y, z)):
            return
        finite_points += 1
        for index, value in enumerate((x, y, z)):
            bounds_min[index] = min(bounds_min[index], value)
            bounds_max[index] = max(bounds_max[index], value)
        if len(voxels) < MINIMUM_LOCALIZATION_VOXELS:
            voxels.add(
                (
                    math.floor(x / LOCALIZATION_VOXEL_SIZE_M),
                    math.floor(y / LOCALIZATION_VOXEL_SIZE_M),
                    math.floor(z / LOCALIZATION_VOXEL_SIZE_M),
                )
            )

    try:
        if data_encoding == "binary":
            expected_bytes = point_step * points
            actual_bytes = path.stat().st_size - payload_offset
            if actual_bytes != expected_bytes:
                raise BundleError(
                    f"PCD binary payload size {actual_bytes} does not match "
                    f"{points} records of {point_step} bytes: {path}"
                )
            with path.open("rb") as stream:
                stream.seek(payload_offset)
                for _ in range(points):
                    record = stream.read(point_step)
                    values = [
                        struct.unpack_from(fmt, record, offset)[0]
                        for offset, _token, fmt, _size in coordinate_fields
                    ]
                    record_voxel(*values)
        else:
            records = 0
            with path.open("rb") as stream:
                stream.seek(payload_offset)
                for raw_line in stream:
                    stripped = raw_line.strip()
                    if not stripped or stripped.startswith(b"#"):
                        continue
                    try:
                        values = stripped.decode("ascii").split()
                    except UnicodeDecodeError as error:
                        raise BundleError(
                            f"PCD ASCII payload is not ASCII: {path}"
                        ) from error
                    if len(values) != token_offset:
                        raise BundleError(
                            f"PCD ASCII record has {len(values)} values; "
                            f"expected {token_offset}: {path}"
                        )
                    try:
                        coordinates = [
                            float(values[token])
                            for _offset, token, _fmt, _size
                            in coordinate_fields
                        ]
                    except ValueError as error:
                        raise BundleError(
                            f"PCD ASCII coordinate is invalid: {path}"
                        ) from error
                    record_voxel(*coordinates)
                    records += 1
            if records != points:
                raise BundleError(
                    f"PCD ASCII record count {records} does not match "
                    f"POINTS {points}: {path}"
                )
    except OSError as error:
        raise BundleError(f"cannot validate PCD payload {path}: {error}") from error

    if len(voxels) < MINIMUM_LOCALIZATION_VOXELS:
        raise BundleError(
            f"PCD has only {len(voxels)} distinct "
            f"{LOCALIZATION_VOXEL_SIZE_M:.1f} m localization voxels; "
            f"at least {MINIMUM_LOCALIZATION_VOXELS} are required"
        )
    return {
        "input_points": points,
        "finite_points": finite_points,
        "voxel_size_m": LOCALIZATION_VOXEL_SIZE_M,
        "minimum_voxels": MINIMUM_LOCALIZATION_VOXELS,
        "verified_voxels": len(voxels),
        "bounds_m": {
            "minimum": bounds_min,
            "maximum": bounds_max,
        },
    }


def validate_grid_within_pcd(
    pcd_quality: dict[str, Any],
    *,
    resolution: float,
    origin: list[float],
    width: int,
    height: int,
    path: Path,
) -> dict[str, Any]:
    yaw = origin[2]
    cosine = math.cos(yaw)
    sine = math.sin(yaw)
    corners: list[tuple[float, float]] = []
    for local_x, local_y in (
        (0.0, 0.0),
        (width * resolution, 0.0),
        (0.0, height * resolution),
        (width * resolution, height * resolution),
    ):
        corners.append(
            (
                origin[0] + cosine * local_x - sine * local_y,
                origin[1] + sine * local_x + cosine * local_y,
            )
        )
    grid_min = [min(value[0] for value in corners), min(value[1] for value in corners)]
    grid_max = [max(value[0] for value in corners), max(value[1] for value in corners)]
    pcd_bounds = pcd_quality["bounds_m"]
    pcd_min = pcd_bounds["minimum"]
    pcd_max = pcd_bounds["maximum"]
    tolerance = max(2.0 * resolution, 0.1)
    if any(
        grid_min[index] < pcd_min[index] - tolerance
        or grid_max[index] > pcd_max[index] + tolerance
        for index in range(2)
    ):
        raise BundleError(
            f"navigation grid world bounds are outside localization PCD "
            f"coverage: {path}"
        )
    return {
        "grid_minimum_xy_m": grid_min,
        "grid_maximum_xy_m": grid_max,
        "tolerance_m": tolerance,
        "within_localization_pcd": True,
    }


def navigation_metadata(
    navigation: dict[str, Any],
    path: Path,
    *,
    require_local_image: bool,
) -> tuple[float, list[float], int, float, float]:
    image = navigation.get("image")
    if not isinstance(image, str) or not image.strip():
        raise BundleError(f"navigation YAML has no image: {path}")
    if require_local_image and image != "map.pgm":
        raise BundleError("navigation YAML must reference local map.pgm")
    try:
        resolution = float(navigation["resolution"])
        origin_value = navigation["origin"]
        if not isinstance(origin_value, list) or len(origin_value) != 3:
            raise TypeError
        origin = [float(item) for item in origin_value]
        negate = int(navigation["negate"])
        occupied = float(navigation["occupied_thresh"])
        free = float(navigation["free_thresh"])
    except (KeyError, TypeError, ValueError) as error:
        raise BundleError(
            f"navigation YAML metadata is incomplete or invalid: {path}"
        ) from error
    if (
        not math.isfinite(resolution)
        or resolution <= 0.0
        or not all(math.isfinite(item) for item in origin)
        or negate not in {0, 1}
        or not math.isfinite(free)
        or not math.isfinite(occupied)
        or free < 0.0
        or occupied > 1.0
        or free >= occupied
    ):
        raise BundleError(f"navigation YAML values are outside valid ranges: {path}")
    return resolution, origin, negate, occupied, free


def validate_pgm_semantics(
    pixels: bytes | list[int],
    maximum: int,
    *,
    negate: int,
    occupied_threshold: float,
    free_threshold: float,
    path: Path,
) -> None:
    probabilities = (
        (value / maximum if negate else (maximum - value) / maximum)
        for value in pixels
    )
    has_occupied = False
    has_free = False
    for probability in probabilities:
        has_occupied = has_occupied or probability > occupied_threshold
        has_free = has_free or probability < free_threshold
        if has_occupied and has_free:
            return
    raise BundleError(
        f"PGM must contain both occupied and free cells under YAML thresholds: {path}"
    )


def validate_geojson(path: Path) -> None:
    try:
        value = json.loads(path.read_text(encoding="utf-8"))
    except (OSError, UnicodeError, json.JSONDecodeError) as error:
        raise BundleError(f"cannot read GeoJSON {path}: {error}") from error
    if (
        not isinstance(value, dict)
        or value.get("type") != "FeatureCollection"
        or not isinstance(value.get("features"), list)
    ):
        raise BundleError(f"GeoJSON must be a FeatureCollection: {path}")


def ensure_regular_file(path: Path, label: str) -> Path:
    resolved = path.expanduser().resolve()
    if not resolved.is_file():
        raise BundleError(f"{label} does not exist or is not a file: {resolved}")
    return resolved


def artifact_entry(bundle_root: Path, path: Path) -> dict[str, Any]:
    relative = path.relative_to(bundle_root).as_posix()
    return {
        "path": relative,
        "sha256": sha256_file(path),
        "bytes": path.stat().st_size,
    }


def empty_geojson() -> str:
    return '{\n  "type": "FeatureCollection",\n  "features": []\n}\n'


def copy_optional(
    source: Path | None,
    destination: Path,
    generated_contents: str | None = None,
) -> bool:
    if source is not None:
        shutil.copy2(ensure_regular_file(source, destination.name), destination)
        return True
    if generated_contents is not None:
        destination.write_text(generated_contents, encoding="utf-8")
        return True
    return False


def create_bundle(
    *,
    source_directory: Path,
    bundle_root: Path,
    site: str,
    map_id: str | None,
    calibration: Path,
    robot_model: str,
    mapping_software: str,
    mapping_version: str,
    height_min: float,
    height_max: float,
    route_graph: Path | None = None,
    keepouts: Path | None = None,
    preview: Path | None = None,
    now: datetime | None = None,
) -> Path:
    """Create a draft bundle using an atomic directory rename."""
    site = validate_name(site, "site")
    map_id = validate_name(map_id or default_map_id(now), "map_id")
    if not robot_model.strip():
        raise BundleError("robot_model cannot be empty")
    if not mapping_software.strip() or not mapping_version.strip():
        raise BundleError("mapping software and version cannot be empty")
    if height_min >= height_max:
        raise BundleError("height_min must be lower than height_max")

    source_directory = source_directory.expanduser().resolve()
    source_pcd = ensure_regular_file(source_directory / "map.pcd", "map PCD")
    source_yaml = ensure_regular_file(source_directory / "map.yaml", "map YAML")
    source_pgm = ensure_regular_file(source_directory / "map.pgm", "map PGM")
    source_trajectory = source_directory / "map.txt"
    if not source_trajectory.is_file():
        source_trajectory = None
    calibration = ensure_regular_file(calibration, "sensor calibration")

    navigation = load_yaml(source_yaml)
    resolution, origin, negate, occupied, free = navigation_metadata(
        navigation, source_yaml, require_local_image=False
    )
    width, height, maximum, pixels = read_pgm(source_pgm)
    validate_pgm_semantics(
        pixels,
        maximum,
        negate=negate,
        occupied_threshold=occupied,
        free_threshold=free,
        path=source_pgm,
    )
    localization_map_quality = validate_pcd(source_pcd)
    cross_format_geometry = validate_grid_within_pcd(
        localization_map_quality,
        resolution=resolution,
        origin=origin,
        width=width,
        height=height,
        path=source_yaml,
    )
    created_at = now or utc_now()
    site_root = bundle_root.expanduser().resolve() / site
    final_path = site_root / map_id
    site_root.mkdir(parents=True, exist_ok=True)
    if final_path.exists() or final_path.is_symlink():
        raise BundleError(f"map bundle already exists and is immutable: {final_path}")

    staging = Path(
        tempfile.mkdtemp(prefix=f".{map_id}.staging-", dir=str(site_root))
    )
    try:
        localization_dir = staging / "localization"
        navigation_dir = staging / "navigation"
        routes_dir = staging / "routes"
        calibration_dir = staging / "calibration"
        keepouts_dir = staging / "keepouts"
        preview_dir = staging / "preview"
        for directory in (
            localization_dir,
            navigation_dir,
            routes_dir,
            calibration_dir,
            keepouts_dir,
            preview_dir,
        ):
            directory.mkdir()

        bundle_pcd = localization_dir / "map.pcd"
        bundle_pgm = navigation_dir / "map.pgm"
        bundle_yaml = navigation_dir / "map.yaml"
        bundle_calibration = calibration_dir / "sensors.yaml"
        bundle_routes = routes_dir / "route_graph.geojson"
        bundle_keepouts = keepouts_dir / "keepout_zones.geojson"

        shutil.copy2(source_pcd, bundle_pcd)
        shutil.copy2(source_pgm, bundle_pgm)
        navigation["image"] = "map.pgm"
        write_yaml(bundle_yaml, navigation)
        shutil.copy2(calibration, bundle_calibration)
        copy_optional(route_graph, bundle_routes, empty_geojson())
        copy_optional(keepouts, bundle_keepouts, empty_geojson())

        artifacts: dict[str, dict[str, Any]] = {
            "localization_pcd": artifact_entry(staging, bundle_pcd),
            "navigation_yaml": artifact_entry(staging, bundle_yaml),
            "navigation_pgm": artifact_entry(staging, bundle_pgm),
            "sensor_calibration": artifact_entry(staging, bundle_calibration),
            "route_graph": artifact_entry(staging, bundle_routes),
            "keepouts": artifact_entry(staging, bundle_keepouts),
        }

        if source_trajectory is not None:
            trajectory = routes_dir / "mapping_trajectory.txt"
            shutil.copy2(source_trajectory, trajectory)
            artifacts["mapping_trajectory"] = artifact_entry(staging, trajectory)
        if preview is not None:
            preview_path = preview_dir / "map.png"
            copy_optional(preview, preview_path)
            artifacts["preview"] = artifact_entry(staging, preview_path)

        manifest = {
            "schema_version": SCHEMA_VERSION,
            "map_id": map_id,
            "site": site,
            "created_at": format_utc(created_at),
            "frame_id": "map",
            "status": "draft",
            "robot_model": robot_model.strip(),
            "mapping": {
                "software": mapping_software.strip(),
                "version": mapping_version.strip(),
                "effective_height_m": {
                    "minimum": float(height_min),
                    "maximum": float(height_max),
                },
                "localization_map": localization_map_quality,
            },
            "geometry": {
                "resolution_m": resolution,
                "width_cells": width,
                "height_cells": height,
                "origin": origin,
                "width_m": width * resolution,
                "height_m": height * resolution,
                "pcd_coverage": cross_format_geometry,
            },
            "artifacts": artifacts,
            "review": {
                "reviewer": None,
                "approved_at": None,
            },
        }
        write_yaml(staging / "manifest.yaml", manifest)
        validate_bundle(
            staging,
            require_approved=False,
            _expected_directory_name=map_id,
        )
        os.rename(staging, final_path)
    except BaseException:
        shutil.rmtree(staging, ignore_errors=True)
        raise
    return final_path


def safe_artifact_path(bundle_path: Path, relative: str) -> Path:
    relative_path = Path(relative)
    if relative_path.is_absolute() or ".." in relative_path.parts:
        raise BundleError(f"artifact path escapes the bundle: {relative!r}")
    resolved = (bundle_path / relative_path).resolve()
    try:
        resolved.relative_to(bundle_path)
    except ValueError as error:
        raise BundleError(f"artifact path escapes the bundle: {relative!r}") from error
    return resolved


def validate_bundle(
    bundle_path: Path,
    *,
    require_approved: bool = False,
    _expected_directory_name: str | None = None,
) -> dict[str, Any]:
    """Validate structure, hashes and cross-file map metadata."""
    bundle_path = bundle_path.expanduser().resolve()
    manifest_path = bundle_path / "manifest.yaml"
    manifest = load_yaml(manifest_path)

    if manifest.get("schema_version") != SCHEMA_VERSION:
        raise BundleError(
            f"unsupported schema_version {manifest.get('schema_version')!r}"
        )
    map_id = validate_name(str(manifest.get("map_id", "")), "map_id")
    site = validate_name(str(manifest.get("site", "")), "site")
    directory_name = _expected_directory_name or bundle_path.name
    if directory_name != map_id:
        raise BundleError(
            f"manifest map_id {map_id!r} does not match directory {directory_name!r}"
        )
    if bundle_path.parent.name != site:
        raise BundleError(
            f"manifest site {site!r} does not match directory "
            f"{bundle_path.parent.name!r}"
        )
    status = manifest.get("status")
    if status not in {"draft", "approved"}:
        raise BundleError(f"unsupported map status: {status!r}")
    review = manifest.get("review")
    if not isinstance(review, dict):
        raise BundleError("manifest review must be a mapping")
    if status == "approved":
        reviewer = review.get("reviewer")
        approved_at = review.get("approved_at")
        if not isinstance(reviewer, str) or not reviewer.strip():
            raise BundleError("approved map bundle has no reviewer")
        if not isinstance(approved_at, str) or not approved_at.strip():
            raise BundleError("approved map bundle has no approval timestamp")
    if require_approved and status != "approved":
        raise BundleError(f"map bundle is not approved: {bundle_path}")

    artifacts = manifest.get("artifacts")
    if not isinstance(artifacts, dict):
        raise BundleError("manifest artifacts must be a mapping")
    missing = REQUIRED_ARTIFACTS.difference(artifacts)
    if missing:
        raise BundleError(f"manifest is missing artifacts: {sorted(missing)}")

    resolved_artifacts: dict[str, Path] = {}
    for name, entry in artifacts.items():
        if not isinstance(entry, dict):
            raise BundleError(f"artifact {name!r} must be a mapping")
        relative = entry.get("path")
        if not isinstance(relative, str):
            raise BundleError(f"artifact {name!r} has no valid path")
        path = safe_artifact_path(bundle_path, relative)
        canonical = CANONICAL_ARTIFACT_PATHS.get(name)
        if canonical is not None and relative != canonical:
            raise BundleError(
                f"artifact {name!r} must use canonical path {canonical!r}"
            )
        if not path.is_file():
            raise BundleError(f"artifact {name!r} is missing: {path}")
        if entry.get("bytes") != path.stat().st_size:
            raise BundleError(f"artifact {name!r} size does not match manifest")
        if entry.get("sha256") != sha256_file(path):
            raise BundleError(f"artifact {name!r} checksum does not match manifest")
        resolved_artifacts[name] = path

    navigation = load_yaml(resolved_artifacts["navigation_yaml"])
    resolution, origin, negate, occupied, free = navigation_metadata(
        navigation,
        resolved_artifacts["navigation_yaml"],
        require_local_image=True,
    )
    width, height, maximum, pixels = read_pgm(
        resolved_artifacts["navigation_pgm"]
    )
    validate_pgm_semantics(
        pixels,
        maximum,
        negate=negate,
        occupied_threshold=occupied,
        free_threshold=free,
        path=resolved_artifacts["navigation_pgm"],
    )
    localization_map_quality = validate_pcd(
        resolved_artifacts["localization_pcd"]
    )
    cross_format_geometry = validate_grid_within_pcd(
        localization_map_quality,
        resolution=resolution,
        origin=origin,
        width=width,
        height=height,
        path=resolved_artifacts["navigation_yaml"],
    )
    mapping = manifest.get("mapping")
    if not isinstance(mapping, dict):
        raise BundleError("manifest mapping must be a mapping")
    recorded_map_quality = mapping.get("localization_map")
    if (
        recorded_map_quality is not None
        and recorded_map_quality != localization_map_quality
    ):
        raise BundleError(
            "PCD localization quality does not match manifest mapping metadata"
        )
    load_yaml(resolved_artifacts["sensor_calibration"])
    validate_geojson(resolved_artifacts["route_graph"])
    validate_geojson(resolved_artifacts["keepouts"])

    geometry = manifest.get("geometry")
    if not isinstance(geometry, dict):
        raise BundleError("manifest geometry must be a mapping")
    recorded_pcd_coverage = geometry.get("pcd_coverage")
    if (
        recorded_pcd_coverage is not None
        and recorded_pcd_coverage != cross_format_geometry
    ):
        raise BundleError(
            "PCD coverage does not match manifest geometry metadata"
        )
    if geometry.get("width_cells") != width or geometry.get("height_cells") != height:
        raise BundleError("PGM dimensions do not match manifest geometry")
    try:
        manifest_resolution = float(geometry["resolution_m"])
        manifest_origin = [float(item) for item in geometry["origin"]]
        width_m = float(geometry["width_m"])
        height_m = float(geometry["height_m"])
    except (KeyError, TypeError, ValueError) as error:
        raise BundleError("manifest geometry is missing or invalid") from error
    if (
        not math.isclose(resolution, manifest_resolution, abs_tol=1e-9)
        or len(manifest_origin) != 3
        or any(
            not math.isclose(value, expected, abs_tol=1e-9)
            for value, expected in zip(manifest_origin, origin)
        )
        or not math.isclose(width_m, width * resolution, abs_tol=1e-9)
        or not math.isclose(height_m, height * resolution, abs_tol=1e-9)
    ):
        raise BundleError(
            "navigation geometry does not match manifest geometry"
        )
    return manifest


def approve_bundle(bundle_path: Path, reviewer: str) -> dict[str, Any]:
    """Mark a validated draft as approved by an explicit reviewer."""
    reviewer = reviewer.strip()
    if not reviewer:
        raise BundleError("reviewer cannot be empty")
    bundle_path = bundle_path.expanduser().resolve()
    manifest = validate_bundle(bundle_path, require_approved=False)
    if manifest["status"] == "approved":
        raise BundleError(f"map bundle is already approved: {bundle_path}")
    manifest["status"] = "approved"
    manifest["review"] = {
        "reviewer": reviewer,
        "approved_at": format_utc(utc_now()),
    }
    write_yaml_atomic(bundle_path / "manifest.yaml", manifest)
    return validate_bundle(bundle_path, require_approved=True)


def set_active_bundle(bundle_path: Path) -> Path:
    """Atomically switch a site's current symlink to an approved bundle."""
    bundle_path = bundle_path.expanduser().resolve()
    validate_bundle(bundle_path, require_approved=True)
    site_root = bundle_path.parent
    active_path = site_root / "current"
    if active_path.exists() and not active_path.is_symlink():
        raise BundleError(f"active path exists and is not a symlink: {active_path}")

    temporary = site_root / f".current-{os.getpid()}"
    try:
        temporary.unlink(missing_ok=True)
        temporary.symlink_to(bundle_path.name, target_is_directory=True)
        os.replace(temporary, active_path)
    finally:
        temporary.unlink(missing_ok=True)
    return active_path


def artifact_paths(manifest: dict[str, Any]) -> Iterable[str]:
    """Return artifact relative paths, primarily for diagnostics/tests."""
    artifacts = manifest.get("artifacts", {})
    return (
        entry["path"]
        for entry in artifacts.values()
        if isinstance(entry, dict) and isinstance(entry.get("path"), str)
    )
