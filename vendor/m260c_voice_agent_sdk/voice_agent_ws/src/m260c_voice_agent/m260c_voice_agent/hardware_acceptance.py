from __future__ import annotations

import argparse
import json
import math
import os
import subprocess
import time
import wave
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .config import load_config_set
from .doctor import VoiceAgentDoctor, summarize


@dataclass
class HardwareStep:
    name: str
    status: str
    command: list[str] = field(default_factory=list)
    returncode: int = 0
    stdout: str = ""
    stderr: str = ""
    details: dict[str, Any] = field(default_factory=dict)


@dataclass
class HardwareAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    link_status: str
    speech_quality_status: str
    steps: list[HardwareStep]
    artifacts: dict[str, str] = field(default_factory=dict)
    speech_required: bool = False
    stimulus_wav: str | None = None


def run_command(name: str, command: list[str], cwd: Path, env: dict[str, str]) -> HardwareStep:
    completed = subprocess.run(command, cwd=str(cwd), env=env, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True)
    return HardwareStep(
        name=name,
        status="ok" if completed.returncode == 0 else "fail",
        command=command,
        returncode=completed.returncode,
        stdout=completed.stdout,
        stderr=completed.stderr,
    )


def doctor_step(workspace: Path, repo_root: Path) -> HardwareStep:
    results = VoiceAgentDoctor(workspace, repo_root, run_hardware_checks=True).run()
    summary = summarize(results)
    status = "fail" if summary.get("fail", 0) else ("warn" if summary.get("warn", 0) else "ok")
    return HardwareStep(
        name="doctor_hardware",
        status=status,
        command=["m260c_voice_doctor"],
        returncode=0 if status != "fail" else 1,
        stdout=json.dumps({"summary": summary, "checks": [asdict(result) for result in results]}, ensure_ascii=False, indent=2),
        details={"summary": summary},
    )


def record_probe_step(workspace: Path, repo_root: Path, output_wav: Path, duration_s: int, env: dict[str, str]) -> HardwareStep:
    audio_cfg = load_config_set(workspace)["audio"]
    capture_device = str(audio_cfg.get("alsa_device", "default"))
    command = [
        "arecord",
        "-D",
        capture_device,
        "-d",
        str(duration_s),
        "-c",
        "1",
        "-r",
        "16000",
        "-f",
        "S16_LE",
        "-t",
        "wav",
        str(output_wav),
    ]
    output_wav.parent.mkdir(parents=True, exist_ok=True)
    return run_command("record_probe", command, repo_root, env)


def playback_record_probe_step(
    workspace: Path,
    repo_root: Path,
    output_wav: Path,
    stimulus_wav: Path,
    duration_s: int,
    env: dict[str, str],
) -> HardwareStep:
    audio_cfg = load_config_set(workspace)["audio"]
    capture_device = str(audio_cfg.get("alsa_device", "default"))
    playback_device = str(audio_cfg.get("playback", {}).get("alsa_device", "default"))
    record_command = [
        "arecord",
        "-D",
        capture_device,
        "-d",
        str(duration_s),
        "-c",
        "1",
        "-r",
        "16000",
        "-f",
        "S16_LE",
        "-t",
        "wav",
        str(output_wav),
    ]
    playback_command = ["aplay", "-D", playback_device, str(stimulus_wav)]
    output_wav.parent.mkdir(parents=True, exist_ok=True)
    record_proc = subprocess.Popen(
        record_command,
        cwd=str(repo_root),
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    time.sleep(0.4)
    playback = subprocess.run(
        playback_command,
        cwd=str(repo_root),
        env=env,
        stdout=subprocess.PIPE,
        stderr=subprocess.PIPE,
        text=True,
    )
    record_stdout, record_stderr = record_proc.communicate(timeout=max(2, duration_s + 3))
    status = "ok" if record_proc.returncode == 0 and playback.returncode == 0 else "fail"
    return HardwareStep(
        name="record_probe",
        status=status,
        command=record_command,
        returncode=record_proc.returncode if record_proc.returncode != 0 else playback.returncode,
        stdout=record_stdout,
        stderr=record_stderr,
        details={
            "mode": "playback_record_stimulus",
            "stimulus_wav": str(stimulus_wav),
            "playback_command": playback_command,
            "playback_returncode": playback.returncode,
            "playback_stdout": playback.stdout,
            "playback_stderr": playback.stderr,
        },
    )


def analyze_probe_step(
    workspace: Path,
    repo_root: Path,
    wav_path: Path,
    output_prefix: Path,
    env: dict[str, str],
    *,
    speech_required: bool = False,
) -> HardwareStep:
    script = workspace / "scripts" / "analyze_audio_quality.py"
    step = run_command(
        "analyze_probe",
        ["python3", str(script), str(wav_path), "--out", str(output_prefix)],
        repo_root,
        env,
    )
    quality_jsonl = output_prefix.with_suffix(".jsonl")
    if step.status == "ok" and quality_jsonl.exists():
        first = quality_jsonl.read_text(encoding="utf-8").splitlines()[0]
        row = json.loads(first)
        verdict = row.get("verdict", "")
        step.details["quality"] = row
        step.details["speech_required"] = speech_required
        if verdict == "clip_risk":
            step.status = "fail"
            step.returncode = 1
        elif verdict == "mostly_noise_or_silence" and speech_required:
            step.status = "fail"
            step.returncode = 1
        elif verdict != "ok":
            step.status = "warn"
    return step


def build_hardware_report(
    workspace: Path,
    repo_root: Path,
    output_dir: Path,
    skip_probe: bool = False,
    duration_s: int = 3,
    speech_required: bool = False,
    stimulus_wav: Path | None = None,
) -> HardwareAcceptanceReport:
    env = dict(os.environ)
    package_path = str(workspace / "src" / "m260c_voice_agent")
    env["PYTHONPATH"] = package_path + (os.pathsep + env["PYTHONPATH"] if env.get("PYTHONPATH") else "")
    output_dir.mkdir(parents=True, exist_ok=True)

    steps: list[HardwareStep] = []
    artifacts: dict[str, str] = {}

    snapshot_dir = output_dir / "hardware_snapshot"
    snapshot_script = workspace / "scripts" / "capture_audio_hardware_snapshot.sh"
    snapshot = run_command("hardware_snapshot", [str(snapshot_script), str(snapshot_dir)], repo_root, env)
    steps.append(snapshot)
    artifacts["hardware_snapshot"] = str(snapshot_dir)

    steps.append(doctor_step(workspace, repo_root))

    if stimulus_wav is not None:
        stimulus_wav = stimulus_wav.expanduser().resolve()
        speech_required = True
        artifacts["stimulus_wav"] = str(stimulus_wav)

    if skip_probe:
        steps.append(HardwareStep(name="record_probe", status="warn", stderr="Probe recording skipped by --skip-probe."))
    else:
        probe_wav = output_dir / "probe.wav"
        artifacts["probe_wav"] = str(probe_wav)
        if stimulus_wav is not None:
            record_duration_s = max(duration_s, _wav_duration_seconds(stimulus_wav) + 1)
            record_step = playback_record_probe_step(workspace, repo_root, probe_wav, stimulus_wav, record_duration_s, env)
        else:
            record_step = record_probe_step(workspace, repo_root, probe_wav, duration_s, env)
        steps.append(record_step)
        if record_step.status == "ok" and probe_wav.exists():
            quality_prefix = output_dir / "probe_quality"
            artifacts["probe_quality_jsonl"] = str(quality_prefix.with_suffix(".jsonl"))
            artifacts["probe_quality_csv"] = str(quality_prefix.with_suffix(".csv"))
            steps.append(analyze_probe_step(workspace, repo_root, probe_wav, quality_prefix, env, speech_required=speech_required))

    link_status = derive_link_status(steps)
    speech_quality_status = derive_speech_quality_status(steps, speech_required=speech_required)
    status = derive_overall_status(steps, link_status=link_status, speech_quality_status=speech_quality_status)
    return HardwareAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        link_status=link_status,
        speech_quality_status=speech_quality_status,
        steps=steps,
        artifacts=artifacts,
        speech_required=speech_required,
        stimulus_wav=str(stimulus_wav) if stimulus_wav else None,
    )


def _wav_duration_seconds(path: Path) -> int:
    with wave.open(str(path), "rb") as wav_file:
        frames = wav_file.getnframes()
        rate = wav_file.getframerate()
    return int(math.ceil(frames / float(rate))) if rate else 0


def derive_link_status(steps: list[HardwareStep]) -> str:
    by_name = {step.name: step for step in steps}
    required_step_names = ["hardware_snapshot", "record_probe"]
    if any(by_name.get(name) is None for name in required_step_names):
        return "unverified"
    if any(by_name[name].status == "fail" for name in required_step_names):
        return "fail"
    if any(by_name[name].status == "warn" for name in required_step_names):
        return "warn"

    alsa_checks = _doctor_checks_by_name(by_name.get("doctor_hardware"))
    required_alsa = ["alsa:capture", "alsa:playback"]
    if not alsa_checks:
        return "warn"
    if any(alsa_checks.get(name) is None for name in required_alsa):
        return "warn"
    if any(str(alsa_checks[name].get("status")) == "fail" for name in required_alsa):
        return "fail"
    if any(str(alsa_checks[name].get("status")) != "ok" for name in required_alsa):
        return "warn"
    return "ok"


def derive_speech_quality_status(steps: list[HardwareStep], *, speech_required: bool) -> str:
    analyze_step = next((step for step in steps if step.name == "analyze_probe"), None)
    if analyze_step is None:
        return "unverified"
    quality = analyze_step.details.get("quality")
    if not isinstance(quality, dict):
        return "unverified"
    verdict = str(quality.get("verdict", "unknown"))
    if not speech_required:
        return "warn" if verdict == "clip_risk" else "unverified"
    stimulus_mode = any(
        step.name == "record_probe" and step.details.get("mode") == "playback_record_stimulus"
        for step in steps
    )
    if stimulus_mode:
        if analyze_step.status == "fail":
            return "stimulus_fail"
        return "stimulus_warn" if analyze_step.status == "warn" else "stimulus_ok"
    if analyze_step.status == "fail":
        return "fail"
    if analyze_step.status == "warn":
        return "warn"
    return "ok"


def derive_overall_status(steps: list[HardwareStep], *, link_status: str, speech_quality_status: str) -> str:
    if link_status == "fail" or speech_quality_status == "fail":
        return "fail"
    if any(step.status == "fail" for step in steps if not _is_stimulus_analysis_step(step, steps)):
        return "fail"
    if (
        link_status in {"warn", "unverified"}
        or speech_quality_status in {"warn", "unverified", "stimulus_ok", "stimulus_warn", "stimulus_fail"}
    ):
        return "warn"
    if any(step.status == "warn" for step in steps):
        return "warn"
    return "ok"


def _is_stimulus_analysis_step(step: HardwareStep, steps: list[HardwareStep]) -> bool:
    if step.name != "analyze_probe":
        return False
    return any(
        candidate.name == "record_probe" and candidate.details.get("mode") == "playback_record_stimulus"
        for candidate in steps
    )


def render_markdown(report: HardwareAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Hardware Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- Link status: `{report.link_status}`",
        f"- Speech quality status: `{report.speech_quality_status}`",
        f"- Speech required: `{str(report.speech_required).lower()}`",
        f"- Stimulus WAV: `{report.stimulus_wav or 'n/a'}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Return code |",
        "| --- | --- | ---: |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | {step.returncode} |")
    diagnostics = _diagnostic_lines(report.steps)
    if diagnostics:
        lines.extend(["", "## Diagnostics", ""])
        lines.extend(diagnostics)
    quality = _probe_quality(report.steps)
    if quality:
        lines.extend(
            [
                "",
                "## Probe Quality",
                "",
                f"- Verdict: `{quality.get('verdict', 'unknown')}`",
                f"- RMS: `{quality.get('rms', 'n/a')}`",
                f"- Peak: `{quality.get('peak', 'n/a')}`",
                f"- Voiced: `{quality.get('voiced_pct', 'n/a')}%`",
                f"- SNR estimate: `{quality.get('snr_db_est', 'n/a')} dB`",
            ]
        )
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for key, value in report.artifacts.items():
            lines.append(f"- `{key}`: `{value}`")
    lines.append("")
    return "\n".join(lines)


def _diagnostic_lines(steps: list[HardwareStep]) -> list[str]:
    lines: list[str] = []
    for step in steps:
        if step.name == "doctor_hardware":
            summary = step.details.get("summary")
            if isinstance(summary, dict):
                lines.append(f"- Doctor summary: `{json.dumps(summary, ensure_ascii=False, sort_keys=True)}`")
            for warning in _doctor_warning_messages(step):
                lines.append(f"- Doctor warning: {warning}")
            continue
        if step.name == "record_probe" and step.details.get("mode") == "playback_record_stimulus":
            lines.append("- Controlled playback-record probe used a known speech WAV as the acoustic stimulus.")
            lines.append("- Stimulus probes are diagnostic only; they depend on speaker/microphone placement, playback volume, room acoustics, and echo path, so they do not replace a live human speech session.")
        if step.status == "ok":
            continue
        excerpt = _first_nonempty_line(step.stderr) or _first_nonempty_line(step.stdout)
        if excerpt:
            lines.append(f"- `{step.name}` {step.status}: {excerpt}")
        if step.name == "analyze_probe" and step.status == "warn" and not step.details.get("speech_required", False):
            lines.append("- Passive probe did not require speech; low RMS or no voiced frames are not hardware-failure evidence by themselves.")
    return lines


def _doctor_checks_by_name(step: HardwareStep | None) -> dict[str, dict[str, Any]]:
    if step is None:
        return {}
    try:
        payload = json.loads(step.stdout)
    except Exception:
        return {}
    checks = payload.get("checks")
    if not isinstance(checks, list):
        return {}
    return {
        str(check.get("name")): check
        for check in checks
        if isinstance(check, dict) and check.get("name") is not None
    }


def _doctor_warning_messages(step: HardwareStep) -> list[str]:
    warnings: list[str] = []
    for check in _doctor_checks_by_name(step).values():
        if check.get("status") == "ok":
            continue
        name = check.get("name", "unknown")
        message = check.get("message", "")
        warnings.append(f"`{name}` {check.get('status')}: {message}")
    return warnings


def _probe_quality(steps: list[HardwareStep]) -> dict[str, Any] | None:
    for step in steps:
        quality = step.details.get("quality")
        if isinstance(quality, dict):
            return quality
    return None


def _first_nonempty_line(text: str, max_len: int = 180) -> str:
    for line in text.splitlines():
        line = line.strip()
        if line:
            return line if len(line) <= max_len else line[: max_len - 3] + "..."
    return ""


def write_report(report: HardwareAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "hardware_acceptance" / stamp


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Generate a hardware acceptance report for M260C capture/playback readiness.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--skip-probe", action="store_true", help="Skip arecord probe recording.")
    parser.add_argument("--duration", type=int, default=3, help="Probe recording duration in seconds.")
    parser.add_argument("--require-speech", action="store_true", help="Treat a silent/low-voice probe as a failed controlled speech-quality check.")
    parser.add_argument("--stimulus-wav", default="", help="Play this WAV through the configured playback device while recording the probe; implies --require-speech.")
    parser.add_argument("--json", action="store_true")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    report = build_hardware_report(
        workspace,
        repo_root,
        output_dir,
        skip_probe=args.skip_probe,
        duration_s=args.duration,
        speech_required=args.require_speech,
        stimulus_wav=Path(args.stimulus_wav) if args.stimulus_wav else None,
    )
    json_path, md_path = write_report(report, output_dir)

    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Hardware acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")

    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
