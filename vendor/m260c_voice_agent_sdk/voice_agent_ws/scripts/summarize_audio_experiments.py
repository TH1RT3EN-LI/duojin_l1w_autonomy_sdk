#!/usr/bin/env python3
from __future__ import annotations

import argparse
import csv
import json
import statistics
from collections import Counter, defaultdict
from pathlib import Path
from typing import Any


NUMERIC_KEYS = (
    "duration_s",
    "rms",
    "peak",
    "clip_pct",
    "voiced_pct",
    "hot_pct",
    "noise_floor_rms",
    "voiced_median_rms",
    "snr_db_est",
)


def load_rows(path: Path) -> list[dict[str, Any]]:
    if path.is_dir():
        csv_path = path / "quality_all.csv"
        if not csv_path.exists():
            csv_path = path / "quality.csv"
    else:
        csv_path = path
    if not csv_path.exists():
        raise SystemExit(f"Quality CSV not found: {csv_path}")

    rows: list[dict[str, Any]] = []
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


def scenario_id(row: dict[str, Any]) -> str:
    return row.get("scenario_id") or row.get("scenario") or "unscoped"


def verdict_summary(rows: list[dict[str, Any]]) -> dict[str, int]:
    return dict(Counter(str(row.get("verdict", "")) for row in rows))


def score_group(rows: list[dict[str, Any]], args: argparse.Namespace) -> tuple[float, list[str]]:
    reasons: list[str] = []
    score = 100.0
    ok_rate = sum(1 for row in rows if row.get("verdict") == "ok") / len(rows) if rows else 0.0
    mean_rms = mean(rows, "rms")
    mean_clip = mean(rows, "clip_pct")
    mean_voiced = mean(rows, "voiced_pct")
    mean_snr = mean(rows, "snr_db_est")
    max_peak = max((float(row.get("peak", 0)) for row in rows), default=0.0)

    if ok_rate < args.min_ok_rate:
        penalty = (args.min_ok_rate - ok_rate) * 80
        score -= penalty
        reasons.append(f"ok_rate {ok_rate:.2f} < {args.min_ok_rate:.2f}")
    if mean_rms < args.min_rms:
        score -= min(30, (args.min_rms - mean_rms) / args.min_rms * 30)
        reasons.append(f"mean_rms {mean_rms:.0f} < {args.min_rms:.0f}")
    if mean_rms > args.max_rms:
        score -= min(20, (mean_rms - args.max_rms) / args.max_rms * 20)
        reasons.append(f"mean_rms {mean_rms:.0f} > {args.max_rms:.0f}")
    if mean_clip > args.max_clip_pct:
        score -= min(35, mean_clip / max(args.max_clip_pct, 0.0001) * 10)
        reasons.append(f"mean_clip_pct {mean_clip:.4f} > {args.max_clip_pct:.4f}")
    if max_peak >= args.max_peak:
        score -= 20
        reasons.append(f"max_peak {max_peak:.0f} >= {args.max_peak:.0f}")
    if mean_voiced < args.min_voiced_pct:
        score -= min(25, (args.min_voiced_pct - mean_voiced) / args.min_voiced_pct * 25)
        reasons.append(f"mean_voiced_pct {mean_voiced:.1f} < {args.min_voiced_pct:.1f}")
    if mean_snr < args.min_snr_db:
        score -= min(25, (args.min_snr_db - mean_snr) / args.min_snr_db * 25)
        reasons.append(f"mean_snr_db {mean_snr:.1f} < {args.min_snr_db:.1f}")

    return max(0.0, round(score, 2)), reasons


def summarize(rows: list[dict[str, Any]], args: argparse.Namespace) -> list[dict[str, Any]]:
    groups: dict[str, list[dict[str, Any]]] = defaultdict(list)
    for row in rows:
        groups[scenario_id(row)].append(row)

    summaries: list[dict[str, Any]] = []
    for sid, group in sorted(groups.items()):
        score, reasons = score_group(group, args)
        first = group[0]
        summaries.append(
            {
                "scenario_id": sid,
                "phase": first.get("phase", ""),
                "distance_m": first.get("distance_m", ""),
                "angle_deg": first.get("angle_deg", ""),
                "speaker_mode": first.get("speaker_mode", ""),
                "noise_mode": first.get("noise_mode", ""),
                "robot_state": first.get("robot_state", ""),
                "voice_style": first.get("voice_style", ""),
                "sample_count": len(group),
                "ok_rate": round(sum(1 for row in group if row.get("verdict") == "ok") / len(group), 4),
                "mean_rms": round(mean(group, "rms"), 2),
                "mean_peak": round(mean(group, "peak"), 2),
                "max_peak": max((float(row.get("peak", 0)) for row in group), default=0),
                "mean_clip_pct": round(mean(group, "clip_pct"), 5),
                "mean_voiced_pct": round(mean(group, "voiced_pct"), 2),
                "mean_snr_db_est": round(mean(group, "snr_db_est"), 2),
                "verdict_counts": verdict_summary(group),
                "score": score,
                "status": "pass" if not reasons else "review",
                "review_reasons": reasons,
            }
        )
    summaries.sort(key=lambda row: (-float(row["score"]), row["scenario_id"]))
    return summaries


def write_csv(rows: list[dict[str, Any]], path: Path) -> None:
    if not rows:
        return
    flat_rows = []
    for row in rows:
        flat = dict(row)
        flat["verdict_counts"] = json.dumps(flat["verdict_counts"], ensure_ascii=False, sort_keys=True)
        flat["review_reasons"] = "; ".join(flat["review_reasons"])
        flat_rows.append(flat)
    with path.open("w", encoding="utf-8", newline="") as handle:
        writer = csv.DictWriter(handle, fieldnames=list(flat_rows[0]))
        writer.writeheader()
        writer.writerows(flat_rows)


def write_report(rows: list[dict[str, Any]], path: Path) -> None:
    lines = [
        "# M260C Audio Experiment Summary",
        "",
        "| Rank | Scenario | Score | Status | Samples | OK rate | RMS | Peak | Clip % | Voiced % | SNR dB | Reasons |",
        "| --- | --- | ---: | --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: | --- |",
    ]
    for idx, row in enumerate(rows, start=1):
        reasons = "; ".join(row["review_reasons"])
        lines.append(
            f"| {idx} | {row['scenario_id']} | {row['score']:.2f} | {row['status']} | "
            f"{row['sample_count']} | {row['ok_rate']:.2f} | {row['mean_rms']:.0f} | "
            f"{row['mean_peak']:.0f} | {row['mean_clip_pct']:.4f} | {row['mean_voiced_pct']:.1f} | "
            f"{row['mean_snr_db_est']:.1f} | {reasons} |"
        )
    lines.extend(
        [
            "",
            "## Interpretation",
            "",
            "- Prefer scenarios with high score, no clipping, stable voiced percentage, and acceptable SNR.",
            "- `review` does not always mean unusable; it means at least one threshold needs human inspection.",
            "- For outdoor or robot-noise runs, compare against the quiet baseline from the same day before changing software thresholds.",
        ]
    )
    path.write_text("\n".join(lines) + "\n", encoding="utf-8")


def main() -> int:
    parser = argparse.ArgumentParser(description="Summarize M260C experiment quality CSV files by scenario.")
    parser.add_argument("path", help="Experiment run directory or quality CSV.")
    parser.add_argument("--out", default="", help="Output prefix for .json/.csv/.md.")
    parser.add_argument("--min-rms", type=float, default=550)
    parser.add_argument("--max-rms", type=float, default=5000)
    parser.add_argument("--max-peak", type=float, default=32760)
    parser.add_argument("--max-clip-pct", type=float, default=0.01)
    parser.add_argument("--min-voiced-pct", type=float, default=20)
    parser.add_argument("--min-snr-db", type=float, default=12)
    parser.add_argument("--min-ok-rate", type=float, default=0.8)
    args = parser.parse_args()

    source = Path(args.path)
    rows = load_rows(source)
    summaries = summarize(rows, args)

    for row in summaries:
        reasons = "; ".join(row["review_reasons"]) or "ok"
        print(
            f"{row['scenario_id']:32s} score={row['score']:6.2f} status={row['status']:6s} "
            f"ok={row['ok_rate']:.2f} rms={row['mean_rms']:.0f} voiced={row['mean_voiced_pct']:.1f} "
            f"snr={row['mean_snr_db_est']:.1f} {reasons}"
        )

    if args.out:
        out = Path(args.out)
    elif source.is_dir():
        out = source / "summary"
    else:
        out = source.with_suffix("")
    out.parent.mkdir(parents=True, exist_ok=True)
    (out.with_suffix(".json")).write_text(json.dumps(summaries, ensure_ascii=False, indent=2) + "\n", encoding="utf-8")
    write_csv(summaries, out.with_suffix(".csv"))
    write_report(summaries, out.with_suffix(".md"))
    print(f"Wrote {out.with_suffix('.json')}")
    print(f"Wrote {out.with_suffix('.csv')}")
    print(f"Wrote {out.with_suffix('.md')}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
