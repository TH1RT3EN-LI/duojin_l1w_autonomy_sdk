from __future__ import annotations

import argparse
import json
import shutil
import subprocess
from dataclasses import asdict, dataclass
from pathlib import Path
from typing import Any

from .action_adapters import validate_action_adapter_config
from .action_fsm import ActionRegistry
from .config import load_config_set, resolve_under, resolve_workspace
from .credentials import CredentialError, load_credentials


@dataclass(frozen=True)
class CheckResult:
    name: str
    status: str
    message: str
    details: dict[str, Any] | None = None

    @property
    def ok(self) -> bool:
        return self.status == "ok"


class VoiceAgentDoctor:
    def __init__(
        self,
        workspace: str | Path | None = None,
        repo_root: str | Path | None = None,
        run_hardware_checks: bool = True,
    ):
        self.workspace = resolve_workspace(workspace)
        self.repo_root = Path(repo_root).expanduser().resolve() if repo_root else self.workspace.parent
        self.run_hardware_checks = run_hardware_checks

    def run(self) -> list[CheckResult]:
        results: list[CheckResult] = []
        configs: dict[str, dict[str, Any]] | None = None

        config_result, configs = self._check_configs()
        results.append(config_result)
        if configs:
            results.extend(
                [
                    check_model_config(configs["model"]),
                    check_audio_config(configs["audio"]),
                    check_actions_config(configs["actions"]),
                    check_vision_config(configs["vision"]),
                    self._check_knowledge(configs["knowledge"]),
                ]
            )
        results.append(self._check_credentials())
        results.append(self._check_logs_dir())
        results.extend(self._check_command_dependencies())
        if self.run_hardware_checks:
            results.extend(self._check_alsa_state(configs["audio"] if configs else {}))
        return results

    def _check_configs(self) -> tuple[CheckResult, dict[str, dict[str, Any]] | None]:
        try:
            configs = load_config_set(self.workspace)
        except Exception as exc:
            return (
                CheckResult(
                    "config",
                    "fail",
                    f"Cannot load config set from {self.workspace / 'config'}: {type(exc).__name__}: {exc}",
                ),
                None,
            )
        required = ["model", "audio", "actions", "knowledge", "vision"]
        missing = [name for name in required if name not in configs]
        if missing:
            return CheckResult("config", "fail", f"Missing loaded config(s): {', '.join(missing)}"), None
        return CheckResult("config", "ok", "Config files loaded.", {"workspace": str(self.workspace)}), configs

    def _check_credentials(self) -> CheckResult:
        try:
            creds = load_credentials(search_start=self.repo_root)
        except CredentialError as exc:
            return CheckResult("credentials", "warn", str(exc))
        except Exception as exc:
            return CheckResult("credentials", "fail", f"Credential loader failed: {type(exc).__name__}: {exc}")
        return CheckResult(
            "credentials",
            "ok",
            "DashScope credentials are present.",
            {"region": creds.region, "workspace_id_present": bool(creds.workspace_id)},
        )

    def _check_knowledge(self, knowledge_cfg: dict[str, Any]) -> CheckResult:
        knowledge_dir = resolve_under(self.workspace, knowledge_cfg.get("knowledge_dir", "knowledge"))
        db_path = resolve_under(self.workspace, knowledge_cfg.get("index_path", ".cache/knowledge.sqlite"))
        markdown_count = len(list(knowledge_dir.rglob("*.md"))) if knowledge_dir.exists() else 0
        details = {
            "knowledge_dir": str(knowledge_dir),
            "markdown_count": markdown_count,
            "index_path": str(db_path),
            "index_exists": db_path.exists(),
        }
        if not knowledge_dir.exists():
            return CheckResult("knowledge", "fail", "Knowledge directory is missing.", details)
        if markdown_count == 0:
            return CheckResult("knowledge", "warn", "Knowledge directory has no Markdown files.", details)
        if not db_path.exists():
            return CheckResult("knowledge", "warn", "Knowledge index is missing; run scripts/rebuild_knowledge_index.sh.", details)
        return CheckResult("knowledge", "ok", "Knowledge files and SQLite index are present.", details)

    def _check_logs_dir(self) -> CheckResult:
        logs_dir = self.workspace / "logs" / "voice_agent"
        try:
            logs_dir.mkdir(parents=True, exist_ok=True)
            probe = logs_dir / ".doctor_write_probe"
            probe.write_text("ok\n", encoding="utf-8")
            probe.unlink(missing_ok=True)
        except Exception as exc:
            return CheckResult("logs", "fail", f"Log directory is not writable: {type(exc).__name__}: {exc}")
        return CheckResult("logs", "ok", "Log directory is writable.", {"path": str(logs_dir)})

    def _check_command_dependencies(self) -> list[CheckResult]:
        dependencies = {
            "arecord": "ALSA capture",
            "aplay": "ALSA playback",
            "powershell.exe": "Windows/WSL bridge helpers",
            "usbipd": "Windows USB/IP attach, usually visible only from Windows PowerShell",
        }
        results = []
        for command, purpose in dependencies.items():
            path = shutil.which(command)
            status = "ok" if path else ("warn" if command in {"powershell.exe", "usbipd"} else "fail")
            message = f"{command} found." if path else f"{command} not found; {purpose} may be unavailable."
            results.append(CheckResult(f"dependency:{command}", status, message, {"purpose": purpose, "path": path}))
        return results

    def _check_alsa_state(self, audio_cfg: dict[str, Any]) -> list[CheckResult]:
        capture_device = str(audio_cfg.get("alsa_device", ""))
        playback_device = str(audio_cfg.get("playback", {}).get("alsa_device", ""))
        capture = _run_command(["arecord", "-l"])
        playback = _run_command(["aplay", "-l"])
        results = [
            _alsa_result("alsa:capture", "capture", capture, capture_device),
            _alsa_result("alsa:playback", "playback", playback, playback_device),
        ]
        return results


def check_model_config(model_cfg: dict[str, Any]) -> CheckResult:
    issues: list[str] = []
    if not str(model_cfg.get("model", "")).strip():
        issues.append("model is empty")
    if model_cfg.get("input_audio_format") != "pcm":
        issues.append("input_audio_format should be pcm")
    if model_cfg.get("output_audio_format") != "pcm":
        issues.append("output_audio_format should be pcm")
    if int(model_cfg.get("output_sample_rate", 0) or 0) != 24000:
        issues.append("output_sample_rate should be 24000 for current playback pipeline")
    if model_cfg.get("manual_turn_detection") is not True:
        issues.append("manual_turn_detection should stay true while local VAD owns turn boundaries")
    if issues:
        return CheckResult("model", "fail", "; ".join(issues), {"model": model_cfg.get("model")})
    return CheckResult("model", "ok", "Realtime model config matches the local VAD/Qwen pipeline.", {"model": model_cfg.get("model")})


def check_audio_config(audio_cfg: dict[str, Any]) -> CheckResult:
    issues: list[str] = []
    if int(audio_cfg.get("input_sample_rate", 0) or 0) != 16000:
        issues.append("input_sample_rate should be 16000")
    if int(audio_cfg.get("input_sample_width", 0) or 0) != 2:
        issues.append("input_sample_width should be 2")
    if int(audio_cfg.get("input_channels", 0) or 0) != 1:
        issues.append("input_channels should be 1")
    if int(audio_cfg.get("frame_ms", 0) or 0) != 20:
        issues.append("frame_ms should be 20")
    vad = audio_cfg.get("vad", {})
    if int(vad.get("min_turn_ms", 0) or 0) < 500:
        issues.append("vad.min_turn_ms is too short for stable Qwen commits")
    if float(vad.get("min_voiced_pct", 0) or 0) <= 0:
        issues.append("vad.min_voiced_pct should be positive to reject noise-only turns")
    details = {
        "capture_device": audio_cfg.get("alsa_device"),
        "playback_device": audio_cfg.get("playback", {}).get("alsa_device"),
        "vad": vad,
    }
    if issues:
        return CheckResult("audio", "fail", "; ".join(issues), details)
    return CheckResult("audio", "ok", "Audio config matches the current M260C baseline.", details)


def check_actions_config(actions_cfg: dict[str, Any]) -> CheckResult:
    try:
        registry = ActionRegistry(actions_cfg)
    except Exception as exc:
        return CheckResult("actions", "fail", f"Action registry failed to load: {type(exc).__name__}: {exc}")
    action_names = sorted(registry.actions)
    if "stop" not in registry.actions:
        return CheckResult("actions", "fail", "Action whitelist must include direct stop.", {"actions": action_names})
    unsafe_direct = [
        name
        for name, spec in registry.actions.items()
        if name != "stop" and bool(spec.get("direct", False))
    ]
    if unsafe_direct:
        return CheckResult("actions", "fail", f"Only stop may be direct; found direct {unsafe_direct}.", {"actions": action_names})
    adapter_ok, adapter_message, adapter_details = validate_action_adapter_config(actions_cfg)
    details = {"actions": action_names, "adapter": adapter_details}
    if not adapter_ok:
        return CheckResult("actions", "fail", adapter_message, details)
    return CheckResult("actions", "ok", f"Action whitelist, confirmation boundary, and adapter are valid: {adapter_message}.", details)


def check_vision_config(vision_cfg: dict[str, Any]) -> CheckResult:
    enabled = bool(vision_cfg.get("enabled", False))
    source = str(vision_cfg.get("source", "static_file")).lower()
    details = {"enabled": enabled, "source": source}
    if source not in {"static_file", "command"}:
        return CheckResult("vision", "fail", f"Unsupported vision source: {source}", details)
    if enabled and source == "static_file" and not str(vision_cfg.get("snapshot_path", "")).strip():
        return CheckResult("vision", "fail", "Enabled static_file vision source requires snapshot_path.", details)
    if enabled and source == "command":
        command = vision_cfg.get("command", [])
        if not isinstance(command, list) or not command:
            return CheckResult("vision", "fail", "Enabled command vision source requires a non-empty command list.", details)
    if not enabled:
        return CheckResult("vision", "warn", "Vision capture is disabled; visual requests will be logged as requested_not_configured.", details)
    return CheckResult("vision", "ok", "Vision capture is configured.", details)


def _run_command(cmd: list[str], timeout_s: float = 3.0) -> dict[str, Any]:
    if shutil.which(cmd[0]) is None:
        return {"available": False, "returncode": None, "stdout": "", "stderr": f"{cmd[0]} not found"}
    try:
        completed = subprocess.run(cmd, stdout=subprocess.PIPE, stderr=subprocess.PIPE, text=True, timeout=timeout_s)
    except subprocess.TimeoutExpired:
        return {"available": True, "returncode": None, "stdout": "", "stderr": "command timed out"}
    except Exception as exc:
        return {"available": True, "returncode": None, "stdout": "", "stderr": f"{type(exc).__name__}: {exc}"}
    return {
        "available": True,
        "returncode": completed.returncode,
        "stdout": completed.stdout,
        "stderr": completed.stderr,
    }


def _alsa_result(name: str, kind: str, result: dict[str, Any], configured_device: str) -> CheckResult:
    combined = (result.get("stdout") or "") + "\n" + (result.get("stderr") or "")
    details = {
        "configured_device": configured_device,
        "returncode": result.get("returncode"),
        "output_excerpt": combined.strip()[:1200],
    }
    if not result.get("available"):
        return CheckResult(name, "fail", f"arecord/aplay command for {kind} is unavailable.", details)
    if "no soundcards found" in combined.lower():
        return CheckResult(name, "warn", f"No ALSA {kind} soundcard is visible in this environment.", details)
    if result.get("returncode") != 0:
        return CheckResult(name, "warn", f"ALSA {kind} listing returned non-zero status.", details)
    if configured_device and not _configured_device_seen(configured_device, combined):
        return CheckResult(name, "warn", f"Configured {kind} device is not shown verbatim by ALSA listing.", details)
    return CheckResult(name, "ok", f"ALSA {kind} listing is available.", details)


def _configured_device_seen(configured_device: str, alsa_output: str) -> bool:
    if configured_device in alsa_output:
        return True
    marker = "CARD="
    if marker not in configured_device:
        return False
    card = configured_device.split(marker, 1)[1].split(",", 1)[0]
    return bool(card and card in alsa_output)


def summarize(results: list[CheckResult]) -> dict[str, int]:
    summary = {"ok": 0, "warn": 0, "fail": 0}
    for result in results:
        summary[result.status] = summary.get(result.status, 0) + 1
    return summary


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Check local readiness of the M260C voice-agent workspace.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--skip-hardware", action="store_true", help="Skip arecord/aplay checks.")
    parser.add_argument("--json", action="store_true", help="Print machine-readable JSON.")
    args = parser.parse_args(argv)

    doctor = VoiceAgentDoctor(args.workspace, args.repo_root, run_hardware_checks=not args.skip_hardware)
    results = doctor.run()
    summary = summarize(results)

    if args.json:
        print(json.dumps({"summary": summary, "checks": [asdict(result) for result in results]}, ensure_ascii=False, indent=2))
    else:
        for result in results:
            print(f"[{result.status.upper():4}] {result.name}: {result.message}")
        print(f"Summary: ok={summary.get('ok', 0)} warn={summary.get('warn', 0)} fail={summary.get('fail', 0)}")

    return 1 if summary.get("fail", 0) else 0


if __name__ == "__main__":
    raise SystemExit(main())
