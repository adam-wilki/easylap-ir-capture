# 31 December 2026 bench session

Board: DOIT ESP32 DEVKIT V1  
RX GPIO: 27  
Sensor: TFDU4100, receive-only  
Tick: 10 MHz  
Idle stop: 700 µs  
Filter: 0  
Firmware: easylap-ir-capture 0.1.0-phase1

## capture_20261231_155425.jsonl

- Transponder: off
- Command: `capture 20`
- Result: 20 frames, 0 dropped, 0 truncated
- Observation: mostly single LOW pulses about 5–7 µs wide, repeating about every 11.4 ms
- Interpretation: room lighting / ambient IR, not a quiet optical baseline
- Transponder ID: none

## capture_20261231_155524.jsonl

- Transponder: on, aimed at the sensor
- Candidate displayed/registered ID: **42067** (user is not 100% sure)
- Command: `capture 100`
- Result: 100 frames, 0 dropped, 0 truncated
- Observation: 79 frames are a repeating 26-pulse burst about 388 µs long
- LOW RXD pulses about 4.0–4.6 µs
- HIGH spaces cluster near 5.5–6.0, 10.4, 15.4, 20.6, 25.5 µs
- Full-burst spacing about 38 ms or 49 ms
- Decode working model: 10 µs cells, start bit, 8 data bits MSB first, pulse = 0, parity bit, 3 ID bytes LSB first, CRC-8 poly 0x07
- Offline decode candidate: 24-bit ID 42067, CRC-8 poly 0x07 matched
- ID decode status: CRC-valid against this capture; first labelled ID was uncertain

## capture_20261231_160406.jsonl

- Transponder: on, aimed at the sensor
- User-reported number: **21754**
- Command: `capture 100`
- Result: 100 frames, 0 dropped, 0 truncated
- Observation: 91 frames are a repeating 22-pulse burst about 404 µs long
- Offline decode candidate: 24-bit ID **46527** (`0x00B5BF`), CRC-8 poly 0x07 matched
- 21754 was not recovered from this waveform
- User later confirmed the marking is **46527**

## capture_20261231_161429.jsonl

- Transponder: on, ID not given in advance
- Command: `capture 100`
- Result: 100 frames, 0 dropped, 0 truncated
- Observation: 78 frames are a repeating 30-pulse burst
- Offline decode candidate: 24-bit ID **41078** (`0x00A076`), CRC-8 poly 0x07 matched

Raw JSONL files are the evidence. These notes are conditions only.
