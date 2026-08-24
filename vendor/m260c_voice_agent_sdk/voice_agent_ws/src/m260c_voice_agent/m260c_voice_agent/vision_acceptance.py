from __future__ import annotations

import argparse
import json
import os
import subprocess
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .config import load_config_set
from .image_capture import capture_image_if_requested


@dataclass
class VisionAcceptanceStep:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class VisionAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    run_dir: str
    steps: list[VisionAcceptanceStep]
    artifacts: dict[str, str] = field(default_factory=dict)


def _ok(name: str, **details: Any) -> VisionAcceptanceStep:
    return VisionAcceptanceStep(name=name, status="ok", details=details)


def _fail(name: str, error: str, **details: Any) -> VisionAcceptanceStep:
    return VisionAcceptanceStep(name=name, status="fail", details=details, error=error)


def _env_with_package(workspace: Path) -> dict[str, str]:
    env = dict(os.environ)
    package_path = str(workspace / "src" / "m260c_voice_agent")
    env["PYTHONPATH"] = package_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    return env


def _session_path_from_output(output: str) -> Path | None:
    for line in output.splitlines():
        if line.startswith("Log: "):
            return Path(line.removeprefix("Log: ").strip())
    return None


def _read_last_jsonl(path: Path) -> dict[str, Any]:
    rows = [line for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if not rows:
        raise ValueError(f"{path} has no JSONL rows")
    payload = json.loads(rows[-1])
    if not isinstance(payload, dict):
        raise ValueError(f"{path} last row is not an object")
    return payload


def build_report(workspace: Path, repo_root: Path | None = None, *, run_dir: Path | None = None) -> VisionAcceptanceReport:
    workspace = workspace.resolve()
    repo_root = repo_root.resolve() if repo_root else workspace.parent
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    run_dir = run_dir or workspace / "logs" / "vision_acceptance" / stamp
    run_dir.mkdir(parents=True, exist_ok=True)
    steps: list[VisionAcceptanceStep] = []
    artifacts: dict[str, str] = {"run_dir": str(run_dir)}

    try:
        configs = load_config_set(workspace)
        result = capture_image_if_requested("请看一下这是什么", configs["vision"], workspace, run_dir / "configured")
        if not result.requested:
            raise AssertionError("visual request was not detected")
        if not bool(configs["vision"].get("enabled", False)) and result.status != "requested_not_configured":
            raise AssertionError(f"disabled vision should log requested_not_configured, got {result.status}")
        steps.append(
            _ok(
                "configured_visual_request_contract",
                enabled=bool(configs["vision"].get("enabled", False)),
                source=configs["vision"].get("source"),
                status=result.status,
                image_file=result.image_file,
                error=result.error,
            )
        )
    except Exception as exc:
        steps.append(_fail("configured_visual_request_contract", f"{type(exc).__name__}: {exc}"))

    try:
        source = run_dir / "sample_camera.jpg"
        source.write_bytes(b"\xff\xd8m260c-test-image\xff\xd9")
        output_dir = run_dir / "static_capture"
        result = capture_image_if_requested(
            "拍一张照片",
            {"enabled": True, "source": "static_file", "snapshot_path": str(source)},
            workspace,
            output_dir,
        )
        if result.status != "captured" or not result.image_file:
            raise AssertionError(f"static capture did not succeed: {result}")
        captured = Path(result.image_file)
        if captured.read_bytes() != source.read_bytes():
            raise AssertionError("captured static image bytes differ from source")
        artifacts["static_capture"] = str(captured)
        steps.append(_ok("static_file_capture_contract", image_file=str(captured), bytes=captured.stat().st_size))
    except Exception as exc:
        steps.append(_fail("static_file_capture_contract", f"{type(exc).__name__}: {exc}"))

    try:
        command = [
            "python3",
            "-m",
            "m260c_voice_agent.runner",
            "--workspace",
            str(workspace),
            "--repo-root",
            str(repo_root),
            "--dry-run",
            "--text",
            "请看一下这是什么",
        ]
        completed = subprocess.run(
            command,
            cwd=str(repo_root),
            env=_env_with_package(workspace),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
        )
        session_path = _session_path_from_output(completed.stdout)
        if completed.returncode != 0:
            raise AssertionError(f"runner returned {completed.returncode}: {completed.stderr}")
        if session_path is None:
            raise AssertionError(f"runner did not print session log path: {completed.stdout}")
        record = _read_last_jsonl(session_path)
        if not record.get("image_status"):
            raise AssertionError(f"runner visual dry-run did not log image_status: {record}")
        artifacts["runner_session"] = str(session_path)
        steps.append(
            _ok(
                "runner_logs_visual_status",
                session_path=str(session_path),
                image_status=record.get("image_status"),
                image_file=record.get("image_file"),
                error=record.get("error"),
            )
        )
    except Exception as exc:
        steps.append(_fail("runner_logs_visual_status", f"{type(exc).__name__}: {exc}"))

    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return VisionAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        status=status,
        run_dir=str(run_dir),
        steps=steps,
        artifacts=artifacts,
    )


def render_markdown(report: VisionAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Vision Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Run dir: `{report.run_dir}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Error |",
        "| --- | --- | --- |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | `{step.error or ''}` |")
    lines.extend(["", "## Artifacts", ""])
    for name, value in report.artifacts.items():
        lines.append(f"- `{name}`: `{value}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "vision_acceptance" / stamp


def write_report(report: VisionAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run local vision request and snapshot acceptance checks.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    report = build_report(workspace, repo_root)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Vision acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
