#!/usr/bin/env python3
"""Offline checks for the locked EZLap decoder."""

from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

from decode_capture import crc8, decode_file, load_frames  # noqa: E402
from decode_capture import bytes_from_starts, decode_chunks, pulse_starts_us  # noqa: E402


FIXTURES = [
    ("captures/capture_20261231_155524.jsonl", 42067),
    ("captures/capture_20261231_160406.jsonl", 46527),
    ("captures/capture_20261231_161429.jsonl", 41078),
]


def decode_frame(frame: dict) -> dict | None:
    starts = pulse_starts_us(frame)
    if not starts:
        return None
    base = starts[0]
    starts = [start - base for start in starts]
    for slip in (0.0, 3.0, 4.0, 5.0, 6.0):
        chunks = bytes_from_starts(starts, slip)
        if not chunks:
            continue
        result = decode_chunks(chunks)
        if result["crc_ok"]:
            return result
    return None


def main() -> int:
    assert crc8(bytes([0x53, 0xA4, 0x00])) == 0xD5
    assert crc8(bytes([0xBF, 0xB5, 0x00])) == 0xA3
    assert crc8(bytes([0x76, 0xA0, 0x00])) == 0x02

    for rel, expected in FIXTURES:
        path = ROOT / rel
        summary = decode_file(path)
        decode = summary["decode"]
        assert decode and decode["crc_ok"], rel
        assert decode["id"] == expected, (rel, decode["id"], expected)

        ids = Counter()
        rejected = 0
        for frame in load_frames(path):
            result = decode_frame(frame)
            if result is None:
                rejected += 1
            else:
                ids[result["id"]] += 1
        assert ids[expected] == summary["full_frames"], (rel, ids, summary["full_frames"])
        assert rejected == summary["frames"] - summary["full_frames"]
        print(f"OK {path.name} id={expected} valid={ids[expected]} rejected={rejected}")

    lighting = ROOT / "captures/capture_20261231_155425.jsonl"
    lighting_ids = Counter()
    for frame in load_frames(lighting):
        result = decode_frame(frame)
        if result:
            lighting_ids[result["id"]] += 1
    assert not lighting_ids, lighting_ids
    print(f"OK {lighting.name} rejected all ambient frames")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
