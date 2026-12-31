#!/usr/bin/env python3
"""Offline decode experiments against captured RXD pulse starts."""

from __future__ import annotations

import json
from collections import Counter
from pathlib import Path


def crc8(data: bytes, poly: int = 0x07, init: int = 0x00) -> int:
    remainder = init
    for byte in data:
        remainder ^= byte
        for _ in range(8):
            if remainder & 0x80:
                remainder = ((remainder << 1) ^ poly) & 0xFF
            else:
                remainder = (remainder << 1) & 0xFF
    return remainder


def load_full_frames(path: Path) -> list[dict]:
    frames = []
    with path.open(encoding="utf-8") as handle:
        for line in handle:
            line = line.strip()
            if line.startswith("{"):
                row = json.loads(line)
                if row.get("type") == "frame":
                    frames.append(row)
    mode = Counter(frame["symbols"] for frame in frames).most_common(1)[0][0]
    return [frame for frame in frames if frame["symbols"] == mode]


def pulse_starts_us(frame: dict) -> list[float]:
    t = 0.0
    starts = []
    for level, ticks in frame["runs"]:
        if level == 0:
            starts.append(t)
        t += ticks / 10.0
    return starts


def median_starts(frames: list[dict]) -> list[float]:
    count = min(len(pulse_starts_us(frame)) for frame in frames)
    cols = [[] for _ in range(count)]
    for frame in frames:
        starts = pulse_starts_us(frame)
        base = starts[0]
        for i in range(count):
            cols[i].append(starts[i] - base)
    cols_sorted = [sorted(col) for col in cols]
    return [col[len(col) // 2] for col in cols_sorted]


def intervals(starts: list[float]) -> list[float]:
    return [round(starts[i] - starts[i - 1], 1) for i in range(1, len(starts))]


def bits_from_starts(starts: list[float], cell: float = 10.0, origin: float | None = None) -> str:
    if origin is None:
        origin = starts[0]
    end = starts[-1]
    n = int(round((end - origin) / cell)) + 1
    marks = ["0"] * n
    for start in starts:
        idx = int(round((start - origin) / cell))
        if 0 <= idx < n:
            marks[idx] = "1"
    return "".join(marks)


def try_parse_ricino(starts: list[float]) -> None:
    gaps = intervals(starts)
    print("  starts", [round(s, 1) for s in starts])
    print("  gaps  ", gaps)
    print("  sample10", bits_from_starts(starts, 10.0))
    print("  sample10_off5", bits_from_starts(starts, 10.0, starts[0] - 0.0))


def brute_ids(starts: list[float], claimed: int) -> None:
    gaps = [starts[i] - starts[i - 1] for i in range(1, len(starts))]
    # Build pulse/no-pulse cells by rounding gap/10, allowing 1.5-cell gaps as 1 cell + 5 us slip.
    cells = [1]
    ok = True
    for gap in gaps:
        # subtract optional 5 us byte slip
        candidates = []
        for slip in (0.0, 4.0, 5.0, 6.0):
            n = int(round((gap - slip) / 10.0))
            err = abs((gap - slip) - n * 10.0)
            if n >= 1 and err <= 2.2:
                candidates.append((err, n, slip))
        if not candidates:
            ok = False
            print(f"  unquantized gap {gap:.1f}")
            break
        candidates.sort()
        n = candidates[0][1]
        cells.extend([0] * (n - 1))
        cells.append(1)
    print(f"  quantized_ok={ok} pulses={sum(cells)} cells={''.join(map(str, cells))} n={len(cells)}")

    # Try several framings against claimed ID.
    targets = {
        "lsb24": claimed & 0xFFFFFF,
        "bswap16": ((claimed & 0xFF) << 8) | ((claimed >> 8) & 0xFF),
    }
    print(f"  claimed={claimed} hex=0x{claimed:04X} lsb_bytes={[claimed & 0xFF, (claimed >> 8) & 0xFF, (claimed >> 16) & 0xFF]}")


def analyse(path: Path, claimed: int, label: str) -> None:
    frames = load_full_frames(path)
    starts = median_starts(frames)
    print(f"{label} {path.name} frames={len(frames)} pulses={len(starts)}")
    try_parse_ricino(starts)
    brute_ids(starts, claimed)
    print()


def main() -> None:
    root = Path(__file__).resolve().parents[1] / "captures"
    analyse(root / "capture_20261231_160406.jsonl", 21754, "ID21754")
    analyse(root / "capture_20261231_155524.jsonl", 42067, "ID42067?")
    for ident in (21754, 42067):
        payload = bytes([ident & 0xFF, (ident >> 8) & 0xFF, (ident >> 16) & 0xFF])
        print(ident, "crc", hex(crc8(payload)), "bytes", list(payload))


if __name__ == "__main__":
    main()
