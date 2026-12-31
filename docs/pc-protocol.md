# EasyLap PC / browser protocol

The commercial EasyLap USB decoder does not send infrared timings to the PC. It decodes the transponder, then appears as a USB HID device. The RC Clubs race-day page connects to that device with WebHID.

Source for the browser side: `https://www.rc-clubs.com/js/timing_systems/easylap.js`.

## USB identity

The page requests:

```js
navigator.hid.requestDevice({ filters: [{ vendorId: 4292, productId: 34489 }] })
```

That is Silicon Labs VID `0x10C4` and EasyLap PID `0x86B9`. The decoder uses a CP2110 HID-to-UART bridge. Windows treats it as a HID device, not a COM port.

The current bench board is a DOIT ESP32 DEVKIT V1. Its USB chip is a CP2102 UART bridge (`VID_10C4&PID_EA60`, COM4). That board cannot appear in the HID picker. An ESP32-S3 with native USB can.

## Host setup

After `device.open()`, the page sends three HID feature reports:

1. Report `0x50`: UART config, 38400 baud, 8N1, no flow control  
   `[0x00, 0x00, 0x96, 0x00, 0x00, 0x00, 0x03, 0x00]`
2. Report `0x41`: enable UART `[0x01]`
3. Report `0x43`: purge both FIFOs `[0x03]`

## Input reports

CP2110 input report IDs `0x01`–`0x3F` carry UART bytes. The report ID is the byte count. The page then parses a length-prefixed stream:

| Start | Length | Meaning |
|---|---:|---|
| `0x0D` | 13 | Transponder pass |
| `0x0B` | 11 | Decoder clock |

Pass packet fields used by the page:

- Transponder: `(b[5] << 16) | (b[4] << 8) | b[3]`
- Time ms: `(b[10] << 24) | (b[9] << 16) | (b[8] << 8) | b[7]`

Clock packet time:

- `(b[6] << 24) | (b[5] << 16) | (b[4] << 8) | b[3]`

The page does not check byte 1. This firmware fills it with the low 8 bits of the sum of the bytes after it, so the field is deterministic. The published Flip Side Racing examples do not match that sum, and the page ignores the field.

Typical packet bodies:

```text
0D CS 84 ID0 ID1 ID2 00 T0 T1 T2 T3 HITS STRENGTH
0B CS 83 T0 T1 T2 T3 14 D0 01 02
```

One pass packet is one lap event. Repeated IR bursts from the same car in the sensing window must be grouped into a single pass.
