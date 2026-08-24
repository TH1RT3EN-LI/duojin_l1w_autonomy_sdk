from __future__ import annotations

import argparse
import json
import os
import subprocess
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .doctor import VoiceAgentDoctor, summarize


@dataclass
class AcceptanceStep:
    name: str
    command: list[str]
    returncode: int
    status: str
    stdout: str = ""
    stderr: str = ""
    details: dict[str, Any] = field(default_factory=dict)


@dataclass
class AcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    steps: list[AcceptanceStep]
    artifacts: dict[str, str] = field(default_factory=dict)


def find_historical_wav(workspace: Path, repo_root: Path) -> Path | None:
    candidates = [
        repo_root / "m260c_offline_dev" / "recordings" / "command_samples" / "20260702_154827_core" / "004_r01.wav",
        workspace / "recordings" / "quality_batch" / "20260708_184223" / "004_r01.wav",
    ]
    for candidate in candidates:
        if candidate.exists():
            return candidate
    return None


def run_command(name: str, command: list[str], cwd: Path, env: dict[str, str]) -> AcceptanceStep:
    completed = subprocess.run(command, cwd=str(cwd), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    return AcceptanceStep(
        name=name,
        command=command,
        returncode=completed.returncode,
        status="ok" if completed.returncode == 0 else "fail",
        stdout=completed.stdout,
        stderr=completed.stderr,
    )


def run_doctor_step(workspace: Path, repo_root: Path) -> AcceptanceStep:
    results = VoiceAgentDoctor(workspace, repo_root, run_hardware_checks=False).run()
    summary = summarize(results)
    status = "fail" if summary.get("fail", 0) else "ok"
    return AcceptanceStep(
        name="doctor_skip_hardware",
        command=["m260c_voice_doctor", "--skip-hardware"],
        returncode=0 if status == "ok" else 1,
        status=status,
        stdout=json.dumps({"summary": summary, "checks": [asdict(result) for result in results]}, ensure_ascii=False, indent=2),
        details={"summary": summary},
    )


def build_report(workspace: Path, repo_root: Path) -> AcceptanceReport:
    env = dict(os.environ)
    package_path = str(workspace / "src" / "m260c_voice_agent")
    env["PYTHONPATH"] = package_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")

    steps: list[AcceptanceStep] = [
        run_command(
            "unit_tests",
            ["python3", "-m", "unittest", "discover", "-s", str(workspace / "src" / "m260c_voice_agent" / "tests")],
            repo_root,
            env,
        ),
        run_doctor_step(workspace, repo_root),
        run_command(
            "dry_run_stop",
            [
                "python3",
                "-m",
                "m260c_voice_agent.runner",
                "--workspace",
                str(workspace),
                "--repo-root",
                str(repo_root),
                "--dry-run",
                "--text",
                "停止",
            ],
            repo_root,
            env,
        ),
        run_command(
            "handoff_acceptance",
            [
                "python3",
                "-m",
                "m260c_voice_agent.handoff_acceptance",
                "--workspace",
                str(workspace),
            ],
            repo_root,
            env,
        ),
        run_command(
            "vision_acceptance",
            [
                "python3",
                "-m",
                "m260c_voice_agent.vision_acceptance",
                "--workspace",
                str(workspace),
                "--repo-root",
                str(repo_root),
            ],
            repo_root,
            env,
        ),
    ]

    wav = find_historical_wav(workspace, repo_root)
    artifacts: dict[str, str] = {}
    if wav:
        artifacts["wav_replay_input"] = str(wav)
        steps.append(
            run_command(
                "wav_vad_replay",
                [
                    "python3",
                    "-m",
                    "m260c_voice_agent.runner",
                    "--workspace",
                    str(workspace),
                    "--repo-root",
                    str(repo_root),
                    "--wav",
                    str(wav),
                ],
                repo_root,
                env,
            )
        )
    else:
        steps.append(
            AcceptanceStep(
                name="wav_vad_replay",
                command=[],
                returncode=0,
                status="warn",
                stderr="No historical WAV sample found; skipped WAV VAD replay.",
            )
        )

    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return AcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        steps=steps,
        artifacts=artifacts,
    )


def write_report(report: AcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def render_markdown(report: AcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Offline Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Return code |",
        "| --- | --- | ---: |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | {step.returncode} |")
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for key, value in report.artifacts.items():
            lines.append(f"- `{key}`: `{value}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "offline_acceptance" / stamp


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate an offline acceptance report for the M260C voice agent.")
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
        print(f"Offline acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")

    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
