#!/usr/bin/env python3
"""Quiet live ID listener. Prints nothing until a transponder is decoded."""

from __future__ import annotations

import json
import sys
import time

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("pyserial is required: python -m pip install pyserial", file=sys.stderr)
    sys.exit(1)


def find_port() -> str | None:
    for port in list_ports.comports():
        text = f"{port.description} {port.hwid}".lower()
        if "cp210" in text or "10c4:ea60" in text or "silicon labs" in text:
            return port.device
    names = [port.device for port in list_ports.comports() if port.device.upper() != "COM1"]
    return names[0] if names else None


def main() -> int:
    port = sys.argv[1] if len(sys.argv) > 1 else find_port()
    if not port:
        print("No ESP32 COM port found.", file=sys.stderr)
        return 1

    seen: dict[int, int] = {}
    last_id = None
    last_change = None

    try:
        ser = serial.Serial(port, 115200, timeout=0.2)
    except serial.SerialException as exc:
        print(f"Could not open {port}: {exc}", file=sys.stderr)
        return 1

    with ser:
        time.sleep(1.2)
        ser.reset_input_buffer()
        ser.write(b"listen\n")
        ser.flush()
        try:
            while True:
                raw = ser.readline()
                if not raw:
                    continue
                line = raw.decode("utf-8", errors="replace").strip()
                if not line.startswith("{"):
                    continue
                try:
                    row = json.loads(line)
                except json.JSONDecodeError:
                    continue
                if row.get("type") != "id":
                    continue
                ident = int(row["id"])
                now = time.perf_counter()
                seen[ident] = seen.get(ident, 0) + 1
                if ident == last_id:
                    continue
                if last_id is None:
                    print(ident, flush=True)
                else:
                    gap_ms = int((now - last_change) * 1000)
                    print(f"{ident}  +{gap_ms} ms", flush=True)
                last_id = ident
                last_change = now
        except KeyboardInterrupt:
            ser.write(b"stop\n")
            ser.flush()

    if seen:
        print()
        for ident, count in seen.items():
            print(f"{ident}  seen {count}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
