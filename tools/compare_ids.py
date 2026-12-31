#!/usr/bin/env python3
"""Compare two raw transponder captures. Does not claim a decoded ID."""

from __future__ import annotations

import json
import statistics
from collections import Counter
from pathlib import Path


def load_frames(path: Path) -> list[dict]:
    frames = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if line.startswith("{"):
                row = json.loads(line)
                if row.get("type") == "frame":
                    frames.append(row)
    return frames


def us(ticks: int) -> float:
    return ticks / 10.0


def full_frames(frames: list[dict]) -> list[dict]:
    counts = Counter(frame["symbols"] for frame in frames)
    mode = counts.most_common(1)[0][0]
    return [frame for frame in frames if frame["symbols"] == mode], mode


def median_runs(frames: list[dict]) -> list[tuple[int, float]]:
    width = min(len(frame["runs"]) for frame in frames)
    out = []
    for i in range(width):
        levels = [frame["runs"][i][0] for frame in frames]
        durs = [frame["runs"][i][1] for frame in frames]
        level = Counter(levels).most_common(1)[0][0]
        out.append((level, us(int(statistics.median(durs)))))
    return out


def high_symbols(runs: list[tuple[int, float]]) -> list[float]:
    return [dur for level, dur in runs if level == 1]


def classify_high(duration_us: float) -> str:
    # Empirical buckets from the two captures, in microseconds.
    buckets = [
        (8.0, "S"),    # ~6 us
        (13.0, "M"),   # ~10-11 us
        (18.0, "L"),   # ~15 us
        (23.0, "XL"),  # ~20 us
        (28.0, "XXL"), # ~25 us
        (40.0, "G1"),  # ~30 us
        (90.0, "G2"),  # ~79 us
    ]
    for limit, name in buckets:
        if duration_us < limit:
            return name
    return "?"


def summarise(label: str, path: Path) -> None:
    frames = load_frames(path)
    full, mode = full_frames(frames)
    runs = median_runs(full)
    highs = high_symbols(runs)
    classes = "".join(classify_high(h) for h in highs)
    gaps = [full[i]["timestamp_us"] - full[i - 1]["timestamp_us"] for i in range(1, len(full))]
    duration = sum(dur for _, dur in runs)
    print(f"{label} {path.name}")
    print(f"  frames={len(frames)} full_mode_symbols={mode} full_count={len(full)}")
    print(f"  median burst duration={duration:.1f} us")
    print(f"  median LOW us={[dur for level, dur in runs if level == 0]}")
    print(f"  median HIGH us={highs}")
    print(f"  HIGH classes={classes}")
    if gaps:
        print(
            f"  full-frame gap us min={min(gaps)} p50={sorted(gaps)[len(gaps)//2]} "
            f"max={max(gaps)} mean={statistics.mean(gaps):.0f}"
        )
    print()


def main() -> None:
    root = Path(__file__).resolve().parents[1] / "captures"
    summarise("ID_A", root / "capture_20261231_155524.jsonl")
    summarise("ID_21754", root / "capture_20261231_160406.jsonl")


if __name__ == "__main__":
    main()
