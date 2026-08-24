from __future__ import annotations

import argparse
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from .config import load_json, resolve_workspace
from .voice_control_service import SERVICE_NAME, SERVICE_VERSION, VoiceControlBackend, with_request_id


@dataclass
class ControlApiContractStep:
    name: str
    status: str
    details: dict[str, Any] = field(default_factory=dict)
    error: str | None = None


@dataclass
class ControlApiContractAcceptanceReport:
    timestamp: str
    workspace: str
    repo_root: str
    status: str
    contract_path: str
    contract_id: str
    service: str
    api_version: str
    steps: list[ControlApiContractStep]
    artifacts: dict[str, str] = field(default_factory=dict)


def _step_ok(name: str, **details: Any) -> ControlApiContractStep:
    return ControlApiContractStep(name=name, status="ok", details=details)


def _step_fail(name: str, error: str, **details: Any) -> ControlApiContractStep:
    return ControlApiContractStep(name=name, status="fail", details=details, error=error)


def _run_step(name: str, fn: Callable[[], dict[str, Any] | None]) -> ControlApiContractStep:
    try:
        return _step_ok(name, **(fn() or {}))
    except Exception as exc:
        return _step_fail(name, f"{type(exc).__name__}: {exc}")


def build_report(workspace: Path, repo_root: Path, *, contract_path: Path | None = None) -> ControlApiContractAcceptanceReport:
    workspace = workspace.resolve()
    repo_root = repo_root.resolve()
    contract_path = contract_path or repo_root / "docs" / "test" / "voice_control_http_api_contract_20260801.json"
    contract = load_json(contract_path)
    backend = VoiceControlBackend(workspace, repo_root, dry_run=True)
    steps = [
        _run_step("contract_metadata", lambda: _check_metadata(contract)),
        _run_step("response_envelope", lambda: _check_response_envelope(contract, backend)),
        _run_step("get_endpoint_shapes", lambda: _check_get_endpoint_shapes(contract, backend)),
        _run_step("post_endpoint_shapes", lambda: _check_post_endpoint_shapes(contract, backend)),
        _run_step("stable_error_codes", lambda: _check_stable_error_codes(contract, backend)),
    ]
    status = "fail" if any(step.status == "fail" for step in steps) else "ok"
    return ControlApiContractAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace),
        repo_root=str(repo_root),
        status=status,
        contract_path=str(contract_path),
        contract_id=str(contract.get("contract_id", "")),
        service=str(contract.get("service", "")),
        api_version=str(contract.get("api_version", "")),
        steps=steps,
        artifacts={"contract": str(contract_path)},
    )


def _check_metadata(contract: dict[str, Any]) -> dict[str, Any]:
    if contract.get("service") != SERVICE_NAME:
        raise AssertionError(f"contract service {contract.get('service')} does not match {SERVICE_NAME}")
    if contract.get("api_version") != SERVICE_VERSION:
        raise AssertionError(f"contract api_version {contract.get('api_version')} does not match {SERVICE_VERSION}")
    endpoints = contract.get("endpoints")
    if not isinstance(endpoints, list) or not endpoints:
        raise AssertionError("contract must define endpoints")
    seen = {(item.get("method"), item.get("path")) for item in endpoints if isinstance(item, dict)}
    required = {
        ("GET", "/health"),
        ("GET", "/voice/status"),
        ("GET", "/guide/scenes"),
        ("GET", "/logs/latest"),
        ("POST", "/guide/play"),
        ("POST", "/guide/stop"),
        ("POST", "/voice/dialogue/start"),
        ("POST", "/voice/dialogue/stop"),
        ("POST", "/voice/dialogue/toggle"),
        ("POST", "/voice/stop"),
    }
    missing = sorted(required - seen)
    if missing:
        raise AssertionError(f"contract missing endpoints: {missing}")
    return {"endpoint_count": len(endpoints)}


def _check_response_envelope(contract: dict[str, Any], backend: VoiceControlBackend) -> dict[str, Any]:
    required = _required_list(contract.get("response_envelope", {}), "required_fields")
    wrapped = with_request_id(backend.health(), request_id="contract-test")
    _require_fields(wrapped, required, "response envelope")
    if wrapped["request_id"] != "contract-test":
        raise AssertionError(f"request_id was not preserved: {wrapped}")
    error_required = _required_list(contract.get("response_envelope", {}), "error_required_fields")
    error = with_request_id(VoiceControlBackend._error("not_found", "missing"), request_id="contract-error")
    _require_fields(error, error_required, "error envelope")
    return {"required_fields": required, "error_required_fields": error_required}


def _check_get_endpoint_shapes(contract: dict[str, Any], backend: VoiceControlBackend) -> dict[str, Any]:
    endpoint_by_path = _endpoint_by_path(contract)
    samples = {
        "/health": backend.health(),
        "/voice/status": backend.status(),
        "/guide/scenes": backend.list_scenes(),
        "/logs/latest": backend.latest_logs(limit=3),
    }
    for path, payload in samples.items():
        endpoint = endpoint_by_path[("GET", path)]
        _require_fields(payload, _required_list(endpoint, "required_response_fields"), path)
    status = samples["/voice/status"]
    _require_fields(status.get("allowed_actions", {}), _required_list(endpoint_by_path[("GET", "/voice/status")], "required_allowed_actions"), "allowed_actions")
    scenes = samples["/guide/scenes"].get("scenes", [])
    if not scenes:
        raise AssertionError("guide scenes sample is empty")
    scene_required = _required_list(endpoint_by_path[("GET", "/guide/scenes")], "required_scene_fields")
    for scene in scenes:
        _require_fields(scene, scene_required, "guide scene")
    return {"checked_get_paths": sorted(path for method, path in endpoint_by_path if method == "GET"), "scene_count": len(scenes)}


def _check_post_endpoint_shapes(contract: dict[str, Any], backend: VoiceControlBackend) -> dict[str, Any]:
    endpoint_by_path = _endpoint_by_path(contract)
    first_scene = backend.registry.list_public(backend.workspace)[0]["id"]
    status, body = backend.play_guide(first_scene, request_id="contract-play")
    if status != 200:
        raise AssertionError(f"/guide/play sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/guide/play")], "required_success_fields"), "/guide/play")
    status, body = backend.stop_guide()
    if status != 200:
        raise AssertionError(f"/guide/stop sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/guide/stop")], "required_success_fields"), "/guide/stop")
    status, body = backend.start_dialogue({"max_turns": 2, "max_seconds": 60}, request_id="contract-dialogue")
    if status != 200:
        raise AssertionError(f"/voice/dialogue/start sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/voice/dialogue/start")], "required_success_fields"), "/voice/dialogue/start")
    status, body = backend.toggle_dialogue()
    if status != 200 or body.get("action") != "stopped":
        raise AssertionError(f"/voice/dialogue/toggle stop sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/voice/dialogue/toggle")], "required_success_fields"), "/voice/dialogue/toggle")
    status, body = backend.stop_dialogue()
    if status != 200:
        raise AssertionError(f"/voice/dialogue/stop sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/voice/dialogue/stop")], "required_success_fields"), "/voice/dialogue/stop")
    status, body = backend.stop_all()
    if status != 200:
        raise AssertionError(f"/voice/stop sample failed: {status} {body}")
    _require_fields(body, _required_list(endpoint_by_path[("POST", "/voice/stop")], "required_success_fields"), "/voice/stop")
    return {"checked_post_paths": sorted(path for method, path in endpoint_by_path if method == "POST")}


def _check_stable_error_codes(contract: dict[str, Any], backend: VoiceControlBackend) -> dict[str, Any]:
    declared = set(_required_list(contract, "stable_error_codes"))
    observed: set[str] = set()
    for status, body in [
        backend.play_guide(""),
        backend.play_guide("missing-scene"),
        backend.start_dialogue({"audio_source": "invalid"}),
    ]:
        if status < 400:
            raise AssertionError(f"expected error response, got {status}: {body}")
        code = body.get("error_code")
        if not isinstance(code, str) or not code:
            raise AssertionError(f"error response lacks error_code: {body}")
        observed.add(code)
    missing = sorted(observed - declared)
    if missing:
        raise AssertionError(f"observed error codes absent from contract: {missing}")
    endpoint_errors = set()
    for endpoint in contract.get("endpoints", []):
        if isinstance(endpoint, dict):
            endpoint_errors.update(str(code) for code in endpoint.get("error_codes", []) if code)
    if not endpoint_errors.issubset(declared):
        raise AssertionError(f"endpoint error_codes absent from stable_error_codes: {sorted(endpoint_errors - declared)}")
    return {"observed_error_codes": sorted(observed), "declared_error_count": len(declared)}


def _endpoint_by_path(contract: dict[str, Any]) -> dict[tuple[str, str], dict[str, Any]]:
    endpoints = contract.get("endpoints")
    if not isinstance(endpoints, list):
        raise AssertionError("contract endpoints must be a list")
    result: dict[tuple[str, str], dict[str, Any]] = {}
    for endpoint in endpoints:
        if isinstance(endpoint, dict):
            result[(str(endpoint.get("method")), str(endpoint.get("path")))] = endpoint
    return result


def _required_list(mapping: Any, key: str) -> list[str]:
    if not isinstance(mapping, dict):
        raise AssertionError(f"expected object for {key}")
    values = mapping.get(key)
    if not isinstance(values, list):
        raise AssertionError(f"{key} must be a list")
    return [str(value) for value in values]


def _require_fields(payload: Any, required: list[str], context: str) -> None:
    if not isinstance(payload, dict):
        raise AssertionError(f"{context} payload is not an object: {payload}")
    missing = [field for field in required if field not in payload]
    if missing:
        raise AssertionError(f"{context} missing fields: {missing}; payload={payload}")


def render_markdown(report: ControlApiContractAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Control API Contract Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Repo root: `{report.repo_root}`",
        f"- Status: `{report.status}`",
        f"- Contract: `{report.contract_path}`",
        f"- Contract ID: `{report.contract_id}`",
        f"- Service: `{report.service}`",
        f"- API version: `{report.api_version}`",
        "",
        "## Steps",
        "",
        "| Step | Status | Error |",
        "| --- | --- | --- |",
    ]
    for step in report.steps:
        lines.append(f"| `{step.name}` | `{step.status}` | `{step.error or ''}` |")
    if report.artifacts:
        lines.extend(["", "## Artifacts", ""])
        for name, path in report.artifacts.items():
            lines.append(f"- `{name}`: `{path}`")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S_%f")
    return workspace / "reports" / "control_api_contract_acceptance" / stamp


def write_report(report: ControlApiContractAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate the machine-readable Android HTTP API contract against the dry-run backend.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--repo-root", default=None)
    parser.add_argument("--contract", default="")
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = resolve_workspace(args.workspace)
    repo_root = Path(args.repo_root).expanduser().resolve() if args.repo_root else workspace.parent
    contract = Path(args.contract).expanduser().resolve() if args.contract else None
    report = build_report(workspace, repo_root, contract_path=contract)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Control API contract acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
