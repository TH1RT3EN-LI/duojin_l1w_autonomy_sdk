#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import statistics
import subprocess
import tempfile
from pathlib import Path
from typing import Any


NUMERIC_KEYS = ("duration_s", "rms", "peak", "clip_pct", "voiced_pct", "snr_db_est")


def existing_quality_csv(path: Path) -> Path | None:
    if path.is_file() and path.suffix == ".csv":
        return path
    for name in ("quality_all.csv", "quality.csv"):
        candidate = path / name
        if candidate.exists():
            return candidate
    return None


def load_source_rows(path: Path, analyzer: Path) -> list[dict[str, Any]]:
    csv_path = existing_quality_csv(path)
    if csv_path:
        return load_rows(csv_path)

    manifest = path / "manifest.tsv"
    with tempfile.TemporaryDirectory(prefix="m260c_baseline_quality_") as tmp:
        out = Path(tmp) / "quality"
        cmd = [str(analyzer), str(path), "--out", str(out)]
        if manifest.exists():
            cmd.extend(["--manifest", str(manifest)])
        subprocess.run(cmd, check=True, stdout=subprocess.DEVNULL)
        return load_rows(out.with_suffix(".csv"))


def load_rows(csv_path: Path) -> list[dict[str, Any]]:
    rows = []
    with csv_path.open("r", encoding="utf-8", newline="") as handle:
        for row in csv.DictReader(handle):
            for key in NUMERIC_KEYS:
                if key in row and row[key] != "":
                    row[key] = float(row[key])
            rows.append(row)
    return rows


def mean(rows: list[dict[str, Any]], key: str) -> float:
    values = [float(row[key]) for row in rows if key in row and row[key] != ""]
    return statistics.mean(values) if values else 0.0


def summarize(name: str, rows: list[dict[str, Any]], source: Path) -> dict[str, Any]:
    devices = sorted({str(row.get("device", "")) for row in rows if row.get("device")})
    durations = sorted({str(row.get("duration_sec", "")) for row in rows if row.get("duration_sec")})
    verdicts: dict[str, int] = {}
    for row in rows:
        verdict = str(row.get("verdict", ""))
        verdicts[verdict] = verdicts.get(verdict, 0) + 1
    return {
        "name": name,
        "source": str(source),
        "sample_count": len(rows),
        "devices": devices,
        "duration_sec_values": durations,
        "mean_duration_s": round(mean(rows, "duration_s"), 3),
        "mean_rms": round(mean(rows, "rms"), 2),
        "mean_peak": round(mean(rows, "peak"), 2),
        "mean_clip_pct": round(mean(rows, "clip_pct"), 5),
        "mean_voiced_pct": round(mean(rows, "voiced_pct"), 2),
        "mean_snr_db_est": round(mean(rows, "snr_db_est"), 2),
        "verdict_counts": verdicts,
    }


def write_report(rows: list[dict[str, Any]], path: Path) -> None:
    lines = [
        "# M260C Baseline Comparison",
        "",
        "| Batch | Samples | Device | Window | RMS | Peak | Clip % | Voiced % | SNR dB | Verdicts |",
        "| --- | ---: | --- | --- | ---: | ---: | ---: | ---: | ---: | --- |",
    ]
    for row in rows:
        devices = ", ".join(row["devices"])
        durations = ", ".join(row["duration_sec_values"])
        verdicts = json.dumps(row["verdict_counts"], ensure_ascii=False, sort_keys=True)
        lines.append(
            f"| {row['name']} | {row['sample_count']} | {devices} | {durations} | "
            f"{row['mean_rms']:.0f} | {row['mean_peak']:.0f} | {row['mean_clip_pct']:.4f} | "
            f"{row['mean_voiced_pct']:.1f} | {row['mean_snr_db_est']:.1f} | {verdicts} |"
        )
    lines.extend(
        [
            "",
            "## Reading",
            "",
            "- If two device aliases differ while all physical variables are fixed, inspect ALSA routing and hardware snapshot.",
            "- If 3s/4s/5s differ mainly in RMS and voiced percentage but not peak or audible quality, the window is mostly changing statistics.",
            "- If the same baseline case differs strongly across rooms, room acoustics, distance, reflection, or ambient noise dominate over capture procedure.",
        ]
    )
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Compare historical and newly recorded M260C audio baselines.")
    parser.add_argument("paths", nargs="*", help="Directories or quality CSV files to compare.")
    parser.add_argument("--label", action="append", default=[], help="Optional labels in the same order as paths.")
    parser.add_argument("--out", default="", help="Output prefix for .json/.md.")
    args = parser.parse_args()

    script_dir = Path(__file__).resolve().parent
    analyzer = script_dir / "analyze_audio_quality.py"
    default_paths = [
        Path("m260c_offline_dev/recordings/command_samples/20260702_154827_core"),
        Path("voice_agent_ws/recordings/quality_batch/20260708_183004"),
        Path("voice_agent_ws/recordings/quality_batch/20260708_184223"),
    ]
    paths = [Path(value) for value in args.paths] if args.paths else default_paths

    summaries = []
    for idx, path in enumerate(paths):
        label = args.label[idx] if idx < len(args.label) else path.name
        summaries.append(summarize(label, load_source_rows(path, analyzer), path))

    for row in summaries:
        print(
            f"{row['name']:32s} n={row['sample_count']:3d} rms={row['mean_rms']:7.2f} "
            f"peak={row['mean_peak']:7.2f} voiced={row['mean_voiced_pct']:6.2f} "
            f"snr={row['mean_snr_db_est']:6.2f} device={','.join(row['devices'])}"
        )

    if args.out:
        out = Path(args.out)
    else:
        out = Path("voice_agent_ws/recordings/baseline_comparison")
    out.parent.mkdir(parents=True, exist_ok=True)
    out.with_suffix(".json").write_text(json.dumps(summaries, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    write_report(summaries, out.with_suffix(".md"))
    print(f"Wrote {out.with_suffix('.json')}")
    print(f"Wrote {out.with_suffix('.md')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
