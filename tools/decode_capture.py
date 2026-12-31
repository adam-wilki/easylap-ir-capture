#!/usr/bin/env python3
"""Decode EZLap/Robitronic-style IR IDs from Phase 1 capture logs."""

from __future__ import annotations

import json
import sys
from collections import Counter
from pathlib import Path


def crc8(data: bytes) -> int:
    remainder = 0
    for byte in data:
        remainder ^= byte
        for _ in range(8):
            if remainder & 0x80:
                remainder = ((remainder << 1) ^ 0x07) & 0xFF
            else:
                remainder = (remainder << 1) & 0xFF
    return remainder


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
    return [sorted(col)[len(col) // 2] for col in cols]


def bytes_from_starts(starts: list[float], slip_us: float) -> list[str] | None:
    chunks = []
    for byte_index in range(4):
        origin = byte_index * (100.0 + slip_us)
        window = ["0"] * 10
        hits = 0
        for start in starts:
            rel = start - origin
            if -2.5 <= rel <= 97.5:
                idx = int(round(rel / 10.0))
                if 0 <= idx < 10:
                    if window[idx] == "0":
                        hits += 1
                    window[idx] = "1"
        if window[0] != "1" or hits == 0:
            return None
        chunks.append("".join(window))
    if sum(chunk.count("1") for chunk in chunks) != len(starts):
        return None
    return chunks


def odd_parity_pulse(value: int) -> bool:
    parity = 1
    extract = value
    while extract:
        parity ^= extract & 1
        extract >>= 1
    return parity == 1


def decode_chunks(chunks: list[str]) -> dict:
    values = []
    parity = []
    parity_ok = True
    for chunk in chunks:
        value = 0
        for bit_char in chunk[1:9]:
            bit = 0 if bit_char == "1" else 1
            value = (value << 1) | bit
        values.append(value)
        pulse = chunk[9] == "1"
        parity.append(pulse)
        if pulse != odd_parity_pulse(value):
            parity_ok = False
    payload = bytes(values[:3])
    ident = payload[0] | (payload[1] << 8) | (payload[2] << 16)
    crc_ok = crc8(payload) == values[3]
    return {
        "bytes": values,
        "parity_pulse": parity,
        "parity_ok": parity_ok,
        "id": ident,
        "crc": values[3],
        "crc_calc": crc8(payload),
        "crc_ok": crc_ok and parity_ok,
        "chunks": chunks,
    }


def decode_file(path: Path) -> dict:
    frames = load_frames(path)
    if not frames:
        raise SystemExit(f"no frames in {path}")
    mode = Counter(frame["symbols"] for frame in frames).most_common(1)[0][0]
    full = [frame for frame in frames if frame["symbols"] == mode]
    starts = median_starts(full)
    best = None
    for slip in (0.0, 3.0, 4.0, 5.0, 6.0):
        chunks = bytes_from_starts(starts, slip)
        if not chunks:
            continue
        result = decode_chunks(chunks)
        result["slip_us"] = slip
        if result["crc_ok"]:
            best = result
            break
        if best is None:
            best = result
    return {
        "path": str(path),
        "frames": len(frames),
        "full_frames": len(full),
        "mode_symbols": mode,
        "starts": [round(s, 1) for s in starts],
        "decode": best,
    }


def main() -> int:
    paths = [Path(arg) for arg in sys.argv[1:]]
    if not paths:
        raise SystemExit("usage: python tools/decode_capture.py captures/file.jsonl")
    for path in paths:
        result = decode_file(path)
        decode = result["decode"]
        print(path.name)
        print(f"  frames={result['frames']} full={result['full_frames']} symbols={result['mode_symbols']}")
        if not decode:
            print("  decode failed")
            continue
        print(f"  chunks={decode['chunks']} slip_us={decode['slip_us']}")
        print(
            f"  bytes={[hex(b) for b in decode['bytes']]} "
            f"id={decode['id']} crc_ok={decode['crc_ok']} "
            f"crc={hex(decode['crc'])} calc={hex(decode['crc_calc'])}"
        )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
