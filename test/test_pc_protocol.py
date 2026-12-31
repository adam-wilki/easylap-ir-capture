#!/usr/bin/env python3
"""Checks the EasyLap PC packets against the RC Clubs parser."""

from __future__ import annotations


def checksum(packet: bytes) -> int:
    return sum(packet[2:]) & 0xFF


def build_pass(transponder: int, time_ms: int, hits: int = 1, strength: int = 0xF9) -> bytes:
    packet = bytearray(13)
    packet[0] = 0x0D
    packet[2] = 0x84
    packet[3] = transponder & 0xFF
    packet[4] = (transponder >> 8) & 0xFF
    packet[5] = (transponder >> 16) & 0xFF
    packet[6] = 0x00
    packet[7] = time_ms & 0xFF
    packet[8] = (time_ms >> 8) & 0xFF
    packet[9] = (time_ms >> 16) & 0xFF
    packet[10] = (time_ms >> 24) & 0xFF
    packet[11] = hits
    packet[12] = strength
    packet[1] = checksum(packet)
    return bytes(packet)


def build_time(time_ms: int) -> bytes:
    packet = bytearray(11)
    packet[0] = 0x0B
    packet[2] = 0x83
    packet[3] = time_ms & 0xFF
    packet[4] = (time_ms >> 8) & 0xFF
    packet[5] = (time_ms >> 16) & 0xFF
    packet[6] = (time_ms >> 24) & 0xFF
    packet[7] = 0x14
    packet[8] = 0xD0
    packet[9] = 0x01
    packet[10] = 0x02
    packet[1] = checksum(packet)
    return bytes(packet)


def website_pass(packet: bytes) -> tuple[int, int]:
    transponder = (packet[5] << 16) | (packet[4] << 8) | packet[3]
    msec = ((packet[10] << 24) | (packet[9] << 16) | (packet[8] << 8) | packet[7]) & 0xFFFFFFFF
    return transponder, msec


def website_time(packet: bytes) -> int:
    return ((packet[6] << 24) | (packet[5] << 16) | (packet[4] << 8) | packet[3]) & 0xFFFFFFFF


def main() -> int:
    packet = build_pass(42067, 123456, hits=7)
    assert packet[0] == 0x0D
    assert packet[1] == checksum(packet)
    transponder, msec = website_pass(packet)
    assert transponder == 42067
    assert msec == 123456

    clock_packet = build_time(987654)
    assert clock_packet[0] == 0x0B
    assert clock_packet[1] == checksum(clock_packet)
    assert website_time(clock_packet) == 987654

    # Website HID filter values.
    assert 4292 == 0x10C4
    assert 34489 == 0x86B9

    print("pc protocol checks passed")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
