from __future__ import annotations

import shutil
import subprocess
from dataclasses import dataclass
from datetime import datetime
from pathlib import Path


VISUAL_REQUEST_TERMS = (
    "look",
    "see",
    "camera",
    "image",
    "photo",
    "看一下",
    "看看",
    "这是什么",
    "拍一张",
    "图像",
)


def should_include_image_once(text: str, flag: bool = False) -> bool:
    if flag:
        return True
    lowered = text.lower()
    return any(term in lowered for term in VISUAL_REQUEST_TERMS)


@dataclass(frozen=True)
class ImageCaptureResult:
    requested: bool
    image_file: str | None = None
    status: str = "not_requested"
    error: str | None = None


def capture_image_if_requested(
    text: str,
    config: dict,
    workspace: Path,
    output_dir: Path,
    flag: bool = False,
) -> ImageCaptureResult:
    if not should_include_image_once(text, flag=flag):
        return ImageCaptureResult(requested=False)

    enabled = bool(config.get("enabled", False))
    if not enabled:
        return ImageCaptureResult(requested=True, status="requested_not_configured")

    source_type = str(config.get("source", "static_file")).lower()
    output_dir.mkdir(parents=True, exist_ok=True)
    output_path = output_dir / f"image_{datetime.now().strftime('%Y%m%d_%H%M%S_%f')}.jpg"

    try:
        if source_type == "static_file":
            source = _resolve_path(config.get("snapshot_path", ""), workspace)
            if source is None or not source.exists():
                return ImageCaptureResult(
                    requested=True,
                    status="capture_failed",
                    error=f"snapshot_path does not exist: {source}",
                )
            shutil.copyfile(source, output_path)
        elif source_type == "command":
            command = config.get("command", [])
            if not isinstance(command, list) or not command:
                return ImageCaptureResult(requested=True, status="capture_failed", error="command source requires a non-empty command list")
            rendered = [str(part).replace("{output}", str(output_path)) for part in command]
            subprocess.run(rendered, cwd=str(workspace), check=True, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=float(config.get("timeout_s", 5)))
            if not output_path.exists():
                return ImageCaptureResult(requested=True, status="capture_failed", error=f"command did not create {output_path}")
        else:
            return ImageCaptureResult(requested=True, status="capture_failed", error=f"unsupported image source: {source_type}")
    except Exception as exc:
        return ImageCaptureResult(requested=True, status="capture_failed", error=f"{type(exc).__name__}: {exc}")

    return ImageCaptureResult(requested=True, image_file=str(output_path), status="captured")


def snapshot_from_config(config: dict, workspace: Path) -> Path | None:
    path = _resolve_path(config.get("snapshot_path", ""), workspace)
    return path if path and path.exists() else None


def _resolve_path(value: str, workspace: Path) -> Path | None:
    if not value:
        return None
    path = Path(value).expanduser()
    return path if path.is_absolute() else workspace / path
