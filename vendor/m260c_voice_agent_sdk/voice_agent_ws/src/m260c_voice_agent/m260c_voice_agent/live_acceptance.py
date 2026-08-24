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

from .session_analysis import SessionAnalysisReport, analyze_session, render_markdown as render_session_markdown


@dataclass
class LiveAcceptanceStep:
    name: str
    command: list[str]
    returncode: int
    status: str
    stdout: str = ""
    stderr: str = ""
    details: dict[str, Any] = field(default_factory=dict)


@dataclass
class LiveAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    audio_source: str
    max_turns: int
    max_seconds: float
    min_turns: int
    session_path: str | None
    steps: list[LiveAcceptanceStep]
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


def run_live_step(
    workspace: Path,
    repo_root: Path,
    *,
    audio_source: str,
    max_turns: int,
    max_seconds: float,
    timeout_s: int,
    actions_config: str = "",
) -> tuple[LiveAcceptanceStep, Path | None]:
    command = [
        "python3",
        "-m",
        "m260c_voice_agent.runner",
        "--workspace",
        str(workspace),
        "--repo-root",
        str(repo_root),
        "--audio-source",
        audio_source,
        "--max-turns",
        str(max_turns),
        "--max-seconds",
        str(max_seconds),
    ]
    if actions_config:
        command.extend(["--actions-config", actions_config])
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
            LiveAcceptanceStep(
                name="bounded_live_qwen_session",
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
            LiveAcceptanceStep(
                name="bounded_live_qwen_session",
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
    audio_source: str = "alsa",
    max_turns: int = 2,
    max_seconds: float = 60.0,
    min_turns: int = 2,
    timeout_s: int = 90,
    actions_config: str = "",
) -> LiveAcceptanceReport:
    steps: list[LiveAcceptanceStep] = []
    step, session_path = run_live_step(
        workspace,
        repo_root,
        audio_source=audio_source,
        max_turns=max_turns,
        max_seconds=max_seconds,
        timeout_s=timeout_s,
        actions_config=actions_config,
    )
    steps.append(step)
    session_report: SessionAnalysisReport | None = None
    if session_path is not None:
        try:
            session_report = analyze_session(session_path, min_turns=min_turns, require_qwen=True)
            steps.append(
                LiveAcceptanceStep(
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
        except Exception as exc:
            steps.append(
                LiveAcceptanceStep(
                    name="session_analysis",
                    command=[],
                    returncode=1,
                    status="fail",
                    stderr=f"{type(exc).__name__}: {exc}",
                )
            )
    status = "fail" if any(item.status == "fail" for item in steps) else "warn" if any(item.status == "warn" for item in steps) else "ok"
    return LiveAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        audio_source=audio_source,
        max_turns=max_turns,
        max_seconds=max_seconds,
        min_turns=min_turns,
        session_path=str(session_path) if session_path else None,
        steps=steps,
        session_report=session_report,
    )


def render_markdown(report: LiveAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Live Qwen Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- Audio source: `{report.audio_source}`",
        f"- Max turns: `{report.max_turns}`",
        f"- Max seconds: `{report.max_seconds:g}`",
        f"- Min turns: `{report.min_turns}`",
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
                f"- Average RMS: `{report.session_report.avg_rms if report.session_report.avg_rms is not None else 'n/a'}`",
                f"- Average voiced percent: `{report.session_report.avg_voiced_pct if report.session_report.avg_voiced_pct is not None else 'n/a'}`",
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
    return workspace / "reports" / "live_acceptance" / stamp


def write_report(report: LiveAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Run a bounded live ALSA/TCP Qwen session and generate an acceptance report.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--audio-source", choices=["alsa", "tcp"], default="alsa")
    parser.add_argument("--max-turns", type=int, default=2)
    parser.add_argument("--max-seconds", type=float, default=60.0)
    parser.add_argument("--min-turns", type=int, default=2)
    parser.add_argument("--timeout-s", type=int, default=90)
    parser.add_argument("--actions-config", default="")
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    report = build_report(
        workspace,
        repo_root,
        audio_source=args.audio_source,
        max_turns=max(0, args.max_turns),
        max_seconds=max(0.0, args.max_seconds),
        min_turns=max(1, args.min_turns),
        timeout_s=max(1, args.timeout_s),
        actions_config=args.actions_config,
    )
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Live Qwen acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")

    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
