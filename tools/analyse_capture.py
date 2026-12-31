#!/usr/bin/env python3
"""Summarise Phase 1 raw RXD capture logs. Does not decode IDs."""

from __future__ import annotations

import json
import statistics
import sys
from collections import Counter
from pathlib import Path


def load_rows(path: Path) -> list[dict]:
    rows = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if line.startswith("{"):
                rows.append(json.loads(line))
    return rows


def summarise(path: Path) -> None:
    rows = load_rows(path)
    session = next((row for row in rows if row.get("type") == "session"), {})
    frames = [row for row in rows if row.get("type") == "frame"]
    summary = next((row for row in rows if row.get("type") == "summary"), {})
    tick_hz = session.get("tick_hz", 10_000_000)
    us = lambda ticks: ticks * 1_000_000 / tick_hz

    print(f"FILE {path.name}")
    print(f"  frames={len(frames)} truncated={sum(1 for f in frames if f.get('truncated'))} summary={summary}")
    print(f"  symbols={Counter(f['symbols'] for f in frames)}")

    lows, highs = [], []
    for frame in frames:
        for level, duration in frame["runs"]:
            (lows if level == 0 else highs).append(duration)

    def dump(name: str, values: list[int]) -> None:
        if not values:
            print(f"  {name}: none")
            return
        ordered = sorted(values)
        clusters = Counter(round(us(v), 1) for v in values)
        print(
            f"  {name}: n={len(values)} min={us(ordered[0]):.1f}us "
            f"p50={us(ordered[len(ordered)//2]):.1f}us max={us(ordered[-1]):.1f}us"
        )
        print(f"    top widths us: {clusters.most_common(10)}")

    dump("LOW", lows)
    dump("HIGH", highs)

    if len(frames) >= 2:
        gaps = [frames[i]["timestamp_us"] - frames[i - 1]["timestamp_us"] for i in range(1, len(frames))]
        print(
            f"  all-frame gaps us: min={min(gaps)} p50={sorted(gaps)[len(gaps)//2]} "
            f"max={max(gaps)} mean={statistics.mean(gaps):.0f}"
        )

    full = [frame for frame in frames if frame["symbols"] == 26]
    print(f"  26-symbol frames: {len(full)}")
    if full:
        quantized = Counter(
            tuple((level, int(round(us(duration)))) for level, duration in frame["runs"])
            for frame in full
        )
        print(f"  unique 26-symbol patterns after 1 us rounding: {len(quantized)}")
        sample = full[0]
        duration_us = us(sum(d for _, d in sample["runs"]))
        print(f"  sample 26-symbol duration: {duration_us:.1f} us")
        print(f"  sample LOW us: {[round(us(d), 1) for level, d in sample['runs'] if level == 0]}")
        print(f"  sample HIGH us: {[round(us(d), 1) for level, d in sample['runs'] if level == 1]}")
        cells = []
        runs = sample["runs"]
        i = 0
        while i < len(runs) - 1:
            if runs[i][0] == 0 and runs[i + 1][0] == 1:
                cells.append(round(us(runs[i][1] + runs[i + 1][1]), 1))
                i += 2
            else:
                i += 1
        print(f"  sample LOW+HIGH cells us: {cells}")
        full_gaps = [
            full[i]["timestamp_us"] - full[i - 1]["timestamp_us"] for i in range(1, len(full))
        ]
        if full_gaps:
            print(
                f"  26-symbol gaps us: min={min(full_gaps)} p50={sorted(full_gaps)[len(full_gaps)//2]} "
                f"max={max(full_gaps)} mean={statistics.mean(full_gaps):.0f}"
            )
            print(f"  26-symbol gap clusters ms: {Counter(round(g / 1000, 1) for g in full_gaps).most_common(8)}")
    print()


def main() -> int:
    paths = [Path(arg) for arg in sys.argv[1:]]
    if not paths:
        capture_dir = Path(__file__).resolve().parents[1] / "captures"
        paths = sorted(capture_dir.glob("capture_*.jsonl"))
    for path in paths:
        summarise(path)
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
