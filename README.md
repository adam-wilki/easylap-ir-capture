# EZLap IR capture

Standalone receiver firmware for a Vishay TFDU4100. The DOIT ESP32 DEVKIT V1 build records and decodes IR. The ESP32-S3 build also presents itself to the PC as the commercial EasyLap USB HID decoder, so the RC Clubs race-day page can connect to it.

The optical protocol is in `docs/protocol.md`. The PC/browser protocol is in `docs/pc-protocol.md`. Confirmed IDs: 42067, 46527, 41078.

The protocol is in `docs/protocol.md`. Confirmed IDs: 42067, 46527, 41078.

The earlier Waveshare ESP32-C3-Zero car-node project is separate and is not modified here.

The race-day page looks for a HID device with VID `0x10C4` and PID `0x86B9`. The DevKit V1 is a CP2102 COM port, so it cannot appear in that picker. Use an ESP32-S3 with native USB for the website test.

## Hardware

Power the TFDU4100 from the ESP32 **3V3** pin. Do not use 5 V or a car battery rail.

Verify the soldered wire colours with a meter before power. The provisional harness is:

| Wire | TFDU4100 | ESP32 DEVKIT V1 |
|---|---|---|
| Red | pins 6+7 VCC and SC | 3V3 |
| Black | pin 8 GND | GND |
| Green | pin 3 TXD | GND |
| Yellow | pin 4 RXD | D27 / GPIO27 |

Leave TFDU4100 pins 1, 2 and 5 open. Fit 100 nF across VCC and GND at the sensor if you can.

On the ESP32-S3 build, move the yellow RXD wire to GPIO4. Power and ground stay the same. Plug the board's native USB port into the PC.

The DevKit photo already has other jumper wires on VIN/GND/3V3. Remove any wire you cannot identify before connecting the sensor.

## Build

```powershell
pio run
pio run -e esp32-s3-devkitc-1
```

Upload the DevKit capture firmware only after the CP2102 COM port appears and you approve the flash:

```powershell
pio run -t upload
pio device monitor
```

Upload the S3 HID decoder firmware to the native USB port:

```powershell
pio run -e esp32-s3-devkitc-1 -t upload
```

This board needs the Silicon Labs CP210x VCP driver. Until that driver is installed, Windows shows the CP2102 with error 28 and no COM port.

## Serial commands

115200 baud.

- `help`
- `status`
- `level` — RXD should read `1` when idle
- `decode 20` — print the next 20 decoded IDs
- `listen` — keep decoding and print only valid IDs

For a quiet multi-car test:

```powershell
python tools/listen_ids.py
```

The terminal stays blank until a transponder ID is decoded. It then prints that ID, and prints again only when the ID changes, with the gap in milliseconds. Press Ctrl+C to stop.
- `capture 100` — print 100 raw frames, then a summary
- `capture_ms 3000`
- `stop`
- `idle 700`
- `filter 0`

Each frame is one JSON line of `[level, duration_ticks]` runs. At 10 MHz, 20 ticks = 2 µs. Timestamps are approximate receive-complete times, not first-edge times. The idle threshold ends a frame; it is not a measurement of the true packet gap.

## PC log

```powershell
python tools/capture_serial.py --list
python tools/capture_serial.py --port COM5 --cmd "capture 100"
```

Logs are written under `captures/`. Nothing is uploaded to the internet.

Check the locked decoder against the saved captures:

```powershell
python test/test_decode.py
python test/test_pc_protocol.py
```

After the S3 firmware is running, open the race-day page, choose EasyLap, and click Connect Timing. The HID picker should list the decoder. The page enables the CP2110 UART, then records one lap each time a transponder enters the sensor window.
