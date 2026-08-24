from __future__ import annotations

import argparse
import json
import os
import re
import subprocess
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .acceptance import find_historical_wav
from .session_analysis import SessionAnalysisReport, analyze_session, render_markdown as render_session_markdown


@dataclass
class OnlineAcceptanceStep:
    name: str
    command: list[str]
    returncode: int
    status: str
    stdout: str = ""
    stderr: str = ""
    details: dict[str, Any] = field(default_factory=dict)


@dataclass
class OnlineAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    wav_input: str | None
    image_input: str | None
    session_path: str | None
    steps: list[OnlineAcceptanceStep]
    session_report: SessionAnalysisReport | None = None


def session_path_from_output(output: str) -> Path | None:
    for line in output.splitlines():
        match = re.search(r"Log:\s*(.+session\.jsonl)\s*$", line)
        if match:
            return Path(match.group(1)).expanduser()
    return None


def _env_with_package(workspace: Path) -> dict[str, str]:
    env = dict(os.environ)
    package_path = str(workspace / "src" / "m260c_voice_agent")
    env["PYTHONPATH"] = package_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    return env


def run_qwen_wav_step(
    workspace: Path,
    repo_root: Path,
    wav: Path,
    timeout_s: int,
    image: Path | None = None,
) -> tuple[OnlineAcceptanceStep, Path | None]:
    command = [
        "python3",
        "-m",
        "m260c_voice_agent.runner",
        "--workspace",
        str(workspace),
        "--repo-root",
        str(repo_root),
        "--qwen-wav",
        str(wav),
    ]
    if image is not None:
        command.extend(["--image", str(image)])
    try:
        completed = subprocess.run(
            command,
            cwd=str(repo_root),
            env=_env_with_package(workspace),
            stdout=subprocess.PIPE,
            stderr=subprocess.PIPE,
            text=True,
            timeout=timeout_s,
        )
        session_path = session_path_from_output(completed.stdout)
        status = "ok" if completed.returncode == 0 and session_path else "fail"
        return (
            OnlineAcceptanceStep(
                name="qwen_wav_replay",
                command=command,
                returncode=completed.returncode,
                status=status,
                stdout=completed.stdout,
                stderr=completed.stderr,
                details={"session_path": str(session_path) if session_path else None},
            ),
            session_path,
        )
    except subprocess.TimeoutExpired as exc:
        return (
            OnlineAcceptanceStep(
                name="qwen_wav_replay",
                command=command,
                returncode=124,
                status="fail",
                stdout=exc.stdout or "",
                stderr=(exc.stderr or "") + f"\nTimed out after {timeout_s}s.",
            ),
            None,
        )


def build_report(
    workspace: Path,
    repo_root: Path,
    *,
    wav: Path | None = None,
    image: Path | None = None,
    min_turns: int = 1,
    timeout_s: int = 180,
) -> OnlineAcceptanceReport:
    selected_wav = wav or find_historical_wav(workspace, repo_root)
    steps: list[OnlineAcceptanceStep] = []
    session_path: Path | None = None
    session_report: SessionAnalysisReport | None = None
    if selected_wav is None:
        steps.append(
            OnlineAcceptanceStep(
                name="select_wav",
                command=[],
                returncode=1,
                status="fail",
                stderr="No WAV input was provided and no historical WAV sample was found.",
            )
        )
    else:
        step, session_path = run_qwen_wav_step(workspace, repo_root, selected_wav, timeout_s, image=image)
        steps.append(step)
        if session_path is not None:
            session_report = analyze_session(session_path, min_turns=min_turns, require_qwen=True)
            steps.append(
                OnlineAcceptanceStep(
                    name="session_analysis",
                    command=[
                        "m260c_voice_session_report",
                        "--session",
                        str(session_path),
                        "--require-qwen",
                        "--min-turns",
                        str(min_turns),
                    ],
                    returncode=0 if session_report.status != "fail" else 1,
                    status=session_report.status,
                    stdout=render_session_markdown(session_report),
                    details={
                        "total_turns": session_report.total_turns,
                        "qwen_event_turns": session_report.qwen_event_turns,
                        "error_turns": session_report.error_turns,
                        "live_qwen_candidate": session_report.live_qwen_candidate,
                    },
                )
            )

    status = "fail" if any(step.status == "fail" for step in steps) else "warn" if any(step.status == "warn" for step in steps) else "ok"
    return OnlineAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        wav_input=str(selected_wav) if selected_wav else None,
        image_input=str(image) if image else None,
        session_path=str(session_path) if session_path else None,
        steps=steps,
        session_report=session_report,
    )


def render_markdown(report: OnlineAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Online Qwen Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- WAV input: `{report.wav_input or 'n/a'}`",
        f"- Image input: `{report.image_input or 'n/a'}`",
        f"- Session: `{report.session_path or 'n/a'}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Return code |",
        "| --- | --- | ---: |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | {step.returncode} |")
    if report.session_report:
        lines.extend(["", "## Session Summary", ""])
        lines.extend(
            [
                f"- Total turns: `{report.session_report.total_turns}`",
                f"- Transcript turns: `{report.session_report.transcript_turns}`",
                f"- Assistant turns: `{report.session_report.assistant_turns}`",
                f"- Qwen event turns: `{report.session_report.qwen_event_turns}`",
                f"- Error turns: `{report.session_report.error_turns}`",
                f"- Live Qwen candidate: `{str(report.session_report.live_qwen_candidate).lower()}`",
            ]
        )
        if report.session_report.issues:
            lines.extend(["", "## Session Issues", ""])
            for issue in report.session_report.issues:
                lines.append(f"- {issue}")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "online_acceptance" / stamp


def write_report(report: OnlineAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run a Qwen WAV replay and generate an online acceptance report.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--wav", default="")
    parser.add_argument("--image", default="", help="Optional JPG/JPEG image to send with the Qwen WAV replay.")
    parser.add_argument("--min-turns", type=int, default=1)
    parser.add_argument("--timeout-s", type=int, default=180)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    wav = Path(args.wav).expanduser().resolve() if args.wav else None
    image = Path(args.image).expanduser().resolve() if args.image else None
    report = build_report(workspace, repo_root, wav=wav, image=image, min_turns=args.min_turns, timeout_s=args.timeout_s)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Online Qwen acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")

    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
