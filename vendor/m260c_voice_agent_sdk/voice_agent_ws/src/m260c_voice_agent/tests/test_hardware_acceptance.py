import json
import tempfile
import unittest
from pathlib import Path
from unittest.mock import patch

from m260c_voice_agent.hardware_acceptance import (
    HardwareAcceptanceReport,
    HardwareStep,
    analyze_probe_step,
    derive_link_status,
    derive_overall_status,
    derive_speech_quality_status,
    render_markdown,
)


class HardwareAcceptanceTest(unittest.TestCase):
    def test_render_markdown_lists_status_and_artifacts(self):
        report = HardwareAcceptanceReport(
            timestamp="2026-07-15T00:00:00+08:00",
            workspace="/tmp/ws",
            repo_root="/tmp",
            status="warn",
            link_status="ok",
            speech_quality_status="unverified",
            stimulus_wav="/tmp/stimulus.wav",
            steps=[
                HardwareStep(name="hardware_snapshot", status="ok", returncode=0),
                HardwareStep(name="doctor_hardware", status="warn", returncode=0),
                HardwareStep(name="record_probe", status="ok", returncode=0, details={"mode": "playback_record_stimulus"}),
            ],
            artifacts={"hardware_snapshot": "/tmp/ws/reports/hardware_snapshot"},
        )

        rendered = render_markdown(report)

        self.assertIn("M260C Voice Agent Hardware Acceptance Report", rendered)
        self.assertIn("Status: `warn`", rendered)
        self.assertIn("Link status: `ok`", rendered)
        self.assertIn("Speech quality status: `unverified`", rendered)
        self.assertIn("Stimulus WAV: `/tmp/stimulus.wav`", rendered)
        self.assertIn("| `doctor_hardware` | `warn` | 0 |", rendered)
        self.assertIn("Controlled playback-record probe", rendered)
        self.assertIn("diagnostic only", rendered)
        self.assertIn("`hardware_snapshot`", rendered)

    def test_render_markdown_includes_diagnostics_and_probe_quality(self):
        report = HardwareAcceptanceReport(
            timestamp="2026-07-15T00:00:00+08:00",
            workspace="/tmp/ws",
            repo_root="/tmp",
            status="warn",
            link_status="ok",
            speech_quality_status="unverified",
            speech_required=False,
            steps=[
                HardwareStep(
                    name="doctor_hardware",
                    status="warn",
                    returncode=0,
                    stdout=json.dumps(
                        {
                            "summary": {"ok": 12, "warn": 1, "fail": 0},
                            "checks": [{"name": "vision", "status": "warn", "message": "disabled"}],
                        }
                    ),
                    details={"summary": {"ok": 12, "warn": 1, "fail": 0}},
                ),
                HardwareStep(
                    name="analyze_probe",
                    status="warn",
                    returncode=0,
                    stdout="probe.wav rms=3 verdict=mostly_noise_or_silence",
                    details={
                        "speech_required": False,
                        "quality": {
                            "verdict": "mostly_noise_or_silence",
                            "rms": 3,
                            "peak": 46,
                            "voiced_pct": 0.0,
                            "snr_db_est": 0,
                        }
                    },
                ),
            ],
        )

        rendered = render_markdown(report)

        self.assertIn("## Diagnostics", rendered)
        self.assertIn("Speech required: `false`", rendered)
        self.assertIn("Doctor summary", rendered)
        self.assertIn("Doctor warning: `vision` warn: disabled", rendered)
        self.assertIn("Passive probe did not require speech", rendered)
        self.assertIn("## Probe Quality", rendered)
        self.assertIn("Verdict: `mostly_noise_or_silence`", rendered)
        self.assertIn("RMS: `3`", rendered)

    def test_derive_link_status_uses_alsa_and_record_probe_not_passive_silence(self):
        doctor_stdout = json.dumps(
            {
                "checks": [
                    {"name": "alsa:capture", "status": "ok"},
                    {"name": "alsa:playback", "status": "ok"},
                    {"name": "vision", "status": "warn"},
                ]
            }
        )
        steps = [
            HardwareStep(name="hardware_snapshot", status="ok", returncode=0),
            HardwareStep(name="doctor_hardware", status="warn", returncode=0, stdout=doctor_stdout),
            HardwareStep(name="record_probe", status="ok", returncode=0),
            HardwareStep(
                name="analyze_probe",
                status="warn",
                returncode=0,
                details={
                    "speech_required": False,
                    "quality": {"verdict": "mostly_noise_or_silence"},
                },
            ),
        ]

        self.assertEqual(derive_link_status(steps), "ok")
        self.assertEqual(derive_speech_quality_status(steps, speech_required=False), "unverified")

    def test_controlled_human_speech_quality_can_pass_when_probe_verdict_is_ok(self):
        steps = [
            HardwareStep(
                name="analyze_probe",
                status="ok",
                returncode=0,
                details={"speech_required": True, "quality": {"verdict": "ok"}},
            ),
        ]

        self.assertEqual(derive_speech_quality_status(steps, speech_required=True), "ok")

    def test_stimulus_probe_is_diagnostic_not_full_speech_completion(self):
        steps = [
            HardwareStep(name="record_probe", status="ok", returncode=0, details={"mode": "playback_record_stimulus"}),
            HardwareStep(
                name="analyze_probe",
                status="ok",
                returncode=0,
                details={"speech_required": True, "quality": {"verdict": "ok"}},
            ),
        ]
        speech_status = derive_speech_quality_status(steps, speech_required=True)

        self.assertEqual(speech_status, "stimulus_ok")
        self.assertEqual(derive_overall_status(steps, link_status="ok", speech_quality_status=speech_status), "warn")

    def test_failed_stimulus_probe_is_warn_not_hardware_fail(self):
        steps = [
            HardwareStep(name="record_probe", status="ok", returncode=0, details={"mode": "playback_record_stimulus"}),
            HardwareStep(
                name="analyze_probe",
                status="fail",
                returncode=1,
                details={"speech_required": True, "quality": {"verdict": "mostly_noise_or_silence"}},
            ),
        ]
        speech_status = derive_speech_quality_status(steps, speech_required=True)

        self.assertEqual(speech_status, "stimulus_fail")
        self.assertEqual(derive_overall_status(steps, link_status="ok", speech_quality_status=speech_status), "warn")

    def test_analyze_probe_only_fails_silence_when_speech_is_required(self):
        with tempfile.TemporaryDirectory() as tmpdir:
            output_prefix = Path(tmpdir) / "probe_quality"
            output_prefix.with_suffix(".jsonl").write_text(
                json.dumps({"verdict": "mostly_noise_or_silence", "rms": 3}) + "\n",
                encoding="utf-8",
            )
            with patch(
                "m260c_voice_agent.hardware_acceptance.run_command",
                side_effect=lambda *_args, **_kwargs: HardwareStep(name="analyze_probe", status="ok", returncode=0),
            ):
                passive = analyze_probe_step(Path(tmpdir), Path(tmpdir), Path(tmpdir) / "probe.wav", output_prefix, {}, speech_required=False)
                controlled = analyze_probe_step(Path(tmpdir), Path(tmpdir), Path(tmpdir) / "probe.wav", output_prefix, {}, speech_required=True)

        self.assertEqual(passive.status, "warn")
        self.assertEqual(passive.returncode, 0)
        self.assertEqual(controlled.status, "fail")
        self.assertEqual(controlled.returncode, 1)


if __name__ == "__main__":
    unittest.main()
