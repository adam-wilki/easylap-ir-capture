#pragma once

#include <Arduino.h>

struct DecodeResult {
  bool ok;
  uint32_t id;
  uint8_t bytes[4];
  const char* reason;
};

DecodeResult decodeRuns(const uint8_t* levels, const uint16_t* durations, uint16_t runCount,
                        uint32_t tickHz);
uint8_t crc8(const uint8_t* data, size_t len);
