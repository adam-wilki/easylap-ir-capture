# EZLap / Robitronic IR protocol

Locked 31 December 2026 from three commercial transponders captured with a TFDU4100 and DOIT ESP32 DEVKIT V1.

Confirmed IDs:

| Capture | Marked ID | Decoded ID | CRC |
|---|---:|---:|---|
| `captures/capture_20261231_155524.jsonl` | 42067 | 42067 | OK |
| `captures/capture_20261231_160406.jsonl` | 46527 | 46527 | OK |
| `captures/capture_20261231_161429.jsonl` | 41078 | 41078 | OK |

## Physical layer

- IR pulses, not 38 kHz remote-control modulation.
- Bit cell about 10 µs.
- TFDU4100 RXD is idle HIGH and pulses LOW.
- Measured RXD pulse width is about 3–4.6 µs. The optical pulse is shorter; the transceiver stretches it.
- A complete burst is about 380–410 µs.
- Bursts repeat on the order of tens of milliseconds.

## Frame

40 cells, four bytes, 10 cells each:

1. Start cell: always a pulse
2. Eight data bits, most-significant bit first
3. Odd-parity cell

A pulse means bit 0. No pulse means bit 1.

There is a small extra gap between bytes, about 3–5 µs on these captures. The decoder allows that slip when mapping pulse start times onto the 10 µs grid.

## Payload

Byte order is least-significant ID byte first:

- Byte 0: ID bits 7..0
- Byte 1: ID bits 15..8
- Byte 2: ID bits 23..16
- Byte 3: CRC-8 of the three ID bytes

CRC-8 parameters:

- polynomial `0x07`
- init `0x00`
- no reflection
- xorout `0x00`

The three confirmed transponders all had ID bits 23..16 equal to 0, so the optical ID matched the printed decimal number. That does not prove every commercial unit is 16-bit.

## Reject rules

A frame is invalid if any of these fail:

- start bit missing
- pulse timing cannot be mapped onto the 40-cell frame
- odd parity mismatch
- CRC mismatch

Invalid frames must not produce a transponder ID.
