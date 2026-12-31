# Capture logs

Save each bench session as its own file. Keep raw serial logs separate from any later analysis.

Record with every file:

- Date and time
- Board and RX GPIO
- Transponder displayed / registered ID
- Distance and aim
- Lighting
- Idle / filter settings
- Whether optics were blocked

Raw logs from `tools/capture_serial.py` land here as `capture_YYYYMMDD_HHMMSS.jsonl`.

Session conditions for 31 December 2026 are in `20261231_session_notes.md`.
