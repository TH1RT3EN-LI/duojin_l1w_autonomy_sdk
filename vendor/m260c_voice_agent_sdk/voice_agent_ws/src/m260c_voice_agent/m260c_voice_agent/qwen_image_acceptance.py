from __future__ import annotations

import argparse
import asyncio
import json
from dataclasses import asdict, dataclass, field
from datetime import datetime
from pathlib import Path
from typing import Any

from .credentials import DashScopeCredentials
from .qwen_realtime import QwenRealtimeClient, RealtimeConfig


@dataclass
class QwenImageAcceptanceReport:
    timestamp: str
    workspace: str
    status: str
    mode: str
    sent_event_types: list[str]
    checks: list[dict[str, Any]] = field(default_factory=list)
    source_refs: list[str] = field(default_factory=list)


class _FakeWebSocket:
    def __init__(self):
        self.sent: list[dict[str, Any]] = []
        self.events = [
            {"type": "response.text.delta", "delta": "ok"},
            {"type": "response.done"},
        ]

    async def send(self, message):
        self.sent.append(json.loads(message))

    async def recv(self):
        if not self.events:
            await asyncio.sleep(1)
            raise AssertionError("unexpected recv")
        return json.dumps(self.events.pop(0))

    async def close(self):
        pass


async def _exercise_client() -> tuple[list[dict[str, Any]], list[dict[str, Any]]]:
    client = QwenRealtimeClient(
        DashScopeCredentials(api_key="test"),
        RealtimeConfig(model="test", endpoint="wss://example.invalid", response_timeout_s=1),
    )
    ws = _FakeWebSocket()
    client.ws = ws
    async def no_pending_events(*_args, **_kwargs):
        return 0
    client._drain_pending_events = no_pending_events
    await client.send_audio_turn(b"\x00" * 640, images=[b"\xff\xd8m260c-test\xff\xd9"])
    checks = []
    sent_types = [event.get("type") for event in ws.sent]
    checks.append(
        {
            "name": "event_sequence",
            "status": "ok"
            if sent_types == ["input_audio_buffer.append", "input_image_buffer.append", "input_audio_buffer.commit", "response.create"]
            else "fail",
            "details": {"sent_types": sent_types},
        }
    )
    image_event = next((event for event in ws.sent if event.get("type") == "input_image_buffer.append"), None)
    checks.append(
        {
            "name": "image_event_shape",
            "status": "ok" if image_event and isinstance(image_event.get("image"), str) and image_event.get("image") else "fail",
            "details": {"has_image_event": bool(image_event), "fields": sorted(image_event.keys()) if image_event else []},
        }
    )
    try:
        await client.append_image(b"not-jpeg")
    except ValueError as exc:
        checks.append(
            {
                "name": "jpeg_payload_validation",
                "status": "ok",
                "details": {"error": str(exc)},
            }
        )
    else:
        checks.append(
            {
                "name": "jpeg_payload_validation",
                "status": "fail",
                "details": {"error": "non-JPEG payload was accepted"},
            }
        )
    return ws.sent, checks


def build_report(workspace: Path) -> QwenImageAcceptanceReport:
    sent, checks = asyncio.run(_exercise_client())
    status = "fail" if any(check["status"] == "fail" for check in checks) else "warn"
    return QwenImageAcceptanceReport(
        timestamp=datetime.now().astimezone().isoformat(),
        workspace=str(workspace.resolve()),
        status=status,
        mode="offline_event_contract_only",
        sent_event_types=[str(event.get("type", "")) for event in sent],
        checks=checks,
        source_refs=[
            "https://www.alibabacloud.com/help/en/model-studio/realtime",
            "Official docs: WebSocket uses input_audio_buffer.append and input_image_buffer.append; JPG/JPEG images are base64 encoded with a 256 KB limit; manual mode commits after sending.",
        ],
    )


def render_markdown(report: QwenImageAcceptanceReport) -> str:
    lines = [
        "# M260C Voice Agent Qwen Realtime Image Acceptance Report",
        "",
        f"- Timestamp: `{report.timestamp}`",
        f"- Workspace: `{report.workspace}`",
        f"- Status: `{report.status}`",
        f"- Mode: `{report.mode}`",
        f"- Sent event types: `{', '.join(report.sent_event_types)}`",
        "",
        "## Checks",
        "",
        "| Check | Status |",
        "| --- | --- |",
    ]
    for check in report.checks:
        lines.append(f"| `{check.get('name')}` | `{check.get('status')}` |")
    lines.extend(["", "## Sources", ""])
    for ref in report.source_refs:
        lines.append(f"- {ref}")
    lines.append("")
    return "\n".join(lines)


def default_output_dir(workspace: Path) -> Path:
    stamp = datetime.now().strftime("%Y%m%d_%H%M%S")
    return workspace / "reports" / "qwen_image_acceptance" / stamp


def write_report(report: QwenImageAcceptanceReport, output_dir: Path) -> tuple[Path, Path]:
    output_dir.mkdir(parents=True, exist_ok=True)
    json_path = output_dir / "report.json"
    md_path = output_dir / "report.md"
    json_path.write_text(json.dumps(asdict(report), ensure_ascii=False, indent=2), encoding="utf-8")
    md_path.write_text(render_markdown(report), encoding="utf-8")
    return json_path, md_path


def main(argv: list[str] | None = None) -> int:
    parser = argparse.ArgumentParser(description="Validate local Qwen Realtime image event construction.")
    parser.add_argument("--workspace", default=None)
    parser.add_argument("--output-dir", default="")
    parser.add_argument("--json", action="store_true", help="Print the JSON report to stdout.")
    args = parser.parse_args(argv)

    workspace = Path(args.workspace).expanduser().resolve() if args.workspace else Path.cwd()
    report = build_report(workspace)
    output_dir = Path(args.output_dir).expanduser().resolve() if args.output_dir else default_output_dir(workspace)
    json_path, md_path = write_report(report, output_dir)
    if args.json:
        print(json.dumps(asdict(report), ensure_ascii=False, indent=2))
    else:
        print(f"Qwen image acceptance status: {report.status}")
        print(f"JSON: {json_path}")
        print(f"Markdown: {md_path}")
    return 1 if report.status == "fail" else 0


if __name__ == "__main__":
    raise SystemExit(main())
