#!/usr/bin/env python3
from __future__ import annotations

import argparse
import audioop
import csv
import json
import math
import statistics
import wave
from pathlib import Path


def read_manifest(path: Path) -> dict[str, dict[str, str]]:
    if not path.exists():
        return {}
    with path.open("r", encoding="utf-8") as handle:
        rows = list(csv.DictReader(handle, delimiter="\t"))
    result = {}
    for row in rows:
        file_value = row.get("file") or row.get("path") or ""
        if file_value:
            result[Path(file_value).name] = row
    return result


def wav_stats(path: Path, voiced_threshold: int = 550, hot_threshold: int = 3000) -> dict:
    with wave.open(str(path), "rb") as wav_file:
        rate = wav_file.getframerate()
        channels = wav_file.getnchannels()
        width = wav_file.getsampwidth()
        frames = wav_file.getnframes()
        data = wav_file.readframes(frames)

    if width != 2:
        raise ValueError(f"{path} is not 16-bit PCM")
    if channels != 1:
        data = audioop.tomono(data, width, 0.5, 0.5)
        channels = 1

    duration_s = frames / rate if rate else 0
    rms = audioop.rms(data, 2) if data else 0
    peak = audioop.max(data, 2) if data else 0
    samples = len(data) // 2
    clipped = 0
    zero_crossings = 0
    prev = None
    for offset in range(0, len(data), 2):
        sample = int.from_bytes(data[offset : offset + 2], "little", signed=True)
        if abs(sample) >= 32760:
            clipped += 1
        if prev is not None and ((sample >= 0 > prev) or (sample < 0 <= prev)):
            zero_crossings += 1
        prev = sample

    frame_bytes = int(rate * 0.02) * 2
    frame_rms = [
        audioop.rms(data[offset : offset + frame_bytes], 2)
        for offset in range(0, max(0, len(data) - frame_bytes + 1), frame_bytes)
    ]
    voiced_frames = [value for value in frame_rms if value >= voiced_threshold]
    hot_frames = [value for value in frame_rms if value >= hot_threshold]
    noise_frames = sorted(frame_rms)[: max(1, len(frame_rms) // 10)] if frame_rms else []
    noise_floor = statistics.median(noise_frames) if noise_frames else 0
    voiced_median = statistics.median(voiced_frames) if voiced_frames else 0
    snr_db = 20 * math.log10(voiced_median / noise_floor) if noise_floor > 0 and voiced_median > 0 else 0

    return {
        "file": str(path),
        "name": path.name,
        "sample_rate": rate,
        "channels": channels,
        "duration_s": round(duration_s, 3),
        "rms": rms,
        "peak": peak,
        "dbfs_rms": round(20 * math.log10(rms / 32768), 2) if rms > 0 else -120,
        "clip_pct": round(clipped / samples * 100, 5) if samples else 0,
        "zero_cross_rate": round(zero_crossings / samples, 5) if samples else 0,
        "voiced_pct": round(len(voiced_frames) / len(frame_rms) * 100, 2) if frame_rms else 0,
        "hot_pct": round(len(hot_frames) / len(frame_rms) * 100, 2) if frame_rms else 0,
        "noise_floor_rms": round(noise_floor, 2),
        "voiced_median_rms": round(voiced_median, 2),
        "snr_db_est": round(snr_db, 2),
    }


def verdict(row: dict) -> str:
    if row["clip_pct"] > 0.01 or row["peak"] >= 32760:
        return "clip_risk"
    if row["voiced_pct"] < 10 and row["rms"] < 550:
        return "mostly_noise_or_silence"
    if row["snr_db_est"] < 8 and row["voiced_pct"] < 25:
        return "low_snr"
    if row["rms"] < 550:
        return "low_level"
    if row["rms"] > 5000:
        return "too_hot"
    return "ok"


def write_outputs(rows: list[dict], out_prefix: Path) -> None:
    out_prefix.parent.mkdir(parents=True, exist_ok=True)
    jsonl = out_prefix.with_suffix(".jsonl")
    csv_path = out_prefix.with_suffix(".csv")
    with jsonl.open("w", encoding="utf-8") as handle:
        for row in rows:
            handle.write(json.dumps(row, ensure_ascii=False, sort_keys=True) + "\n")
    if rows:
        with csv_path.open("w", encoding="utf-8", newline="") as handle:
            writer = csv.DictWriter(handle, fieldnames=list(rows[0]))
            writer.writeheader()
            writer.writerows(rows)
    print(f"Wrote {jsonl}")
    print(f"Wrote {csv_path}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Analyze 16 kHz mono WAV quality for M260C voice-agent tests.")
    parser.add_argument("paths", nargs="+", help="WAV files or directories containing WAV files.")
    parser.add_argument("--manifest", default="", help="Optional TSV manifest with phrase metadata.")
    parser.add_argument("--out", default="", help="Output prefix for .jsonl and .csv.")
    parser.add_argument("--voiced-threshold", type=int, default=550)
    parser.add_argument("--hot-threshold", type=int, default=3000)
    args = parser.parse_args()

    wavs: list[Path] = []
    for value in args.paths:
        path = Path(value)
        if path.is_dir():
            wavs.extend(sorted(path.rglob("*.wav")))
        else:
            wavs.append(path)
    manifest = read_manifest(Path(args.manifest)) if args.manifest else {}

    rows = []
    for wav_path in wavs:
        row = wav_stats(wav_path, args.voiced_threshold, args.hot_threshold)
        row.update({k: v for k, v in manifest.get(wav_path.name, {}).items() if k not in row})
        row["verdict"] = verdict(row)
        rows.append(row)

    for row in rows:
        phrase = row.get("phrase", "")
        print(
            f"{row['name']:22s} dur={row['duration_s']:5.2f}s rms={row['rms']:5d} "
            f"peak={row['peak']:5d} clip={row['clip_pct']:7.4f}% voiced={row['voiced_pct']:5.1f}% "
            f"snr={row['snr_db_est']:5.1f} verdict={row['verdict']} {phrase}"
        )

    if rows:
        print("\nSummary:")
        for key in ("duration_s", "rms", "peak", "clip_pct", "voiced_pct", "snr_db_est"):
            print(f"  {key}: mean={statistics.mean(row[key] for row in rows):.2f}")

    if args.out:
        write_outputs(rows, Path(args.out))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
