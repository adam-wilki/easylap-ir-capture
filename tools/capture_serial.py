#!/usr/bin/env python3
"""Save ESP32 IR-capture serial output to a timestamped log file.

Examples:
  python tools/capture_serial.py --list
  python tools/capture_serial.py --port COM5
  python tools/capture_serial.py --port COM5 --cmd "capture 100"
"""

from __future__ import annotations

import argparse
import datetime as dt
import sys
import time
from pathlib import Path

try:
    import serial
    from serial.tools import list_ports
except ImportError:
    print("pyserial is required: python -m pip install pyserial", file=sys.stderr)
    sys.exit(1)


def list_serial_ports() -> None:
    ports = list(list_ports.comports())
    if not ports:
        print("No serial ports found.")
        return
    for port in ports:
        print(f"{port.device:8}  {port.description}")


def main() -> int:
    parser = argparse.ArgumentParser(description="Log EZLap IR capture serial output")
    parser.add_argument("--list", action="store_true", help="List Windows COM ports and exit")
    parser.add_argument("--port", help="COM port, for example COM5")
    parser.add_argument("--baud", type=int, default=115200)
    parser.add_argument("--cmd", action="append", default=[], help="Command to send after opening")
    parser.add_argument(
        "--out-dir",
        default=str(Path(__file__).resolve().parents[1] / "captures"),
        help="Directory for timestamped log files",
    )
    parser.add_argument("--seconds", type=float, default=0, help="Stop after N seconds; 0 = until Ctrl+C")
    args = parser.parse_args()

    if args.list or not args.port:
        list_serial_ports()
        if not args.port:
            print("Pass --port COMx after the CP2102 driver is installed.")
            return 0 if args.list else 1

    out_dir = Path(args.out_dir)
    out_dir.mkdir(parents=True, exist_ok=True)
    stamp = dt.datetime.now().strftime("%Y%m%d_%H%M%S")
    out_path = out_dir / f"capture_{stamp}.jsonl"

    print(f"Opening {args.port} at {args.baud} baud")
    print(f"Writing {out_path}")
    print("Ctrl+C to stop")

    with serial.Serial(args.port, args.baud, timeout=0.2) as ser, out_path.open(
        "w", encoding="utf-8", newline="\n"
    ) as log:
        time.sleep(0.4)
        ser.reset_input_buffer()
        for cmd in args.cmd:
            ser.write((cmd.strip() + "\n").encode("utf-8"))
            ser.flush()
            time.sleep(0.05)

        started = time.time()
        try:
            while True:
                raw = ser.readline()
                if raw:
                    line = raw.decode("utf-8", errors="replace")
                    sys.stdout.write(line)
                    sys.stdout.flush()
                    log.write(line)
                    log.flush()
                if args.seconds and (time.time() - started) >= args.seconds:
                    break
        except KeyboardInterrupt:
            print("\nStopped")

    print(f"Saved {out_path}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
