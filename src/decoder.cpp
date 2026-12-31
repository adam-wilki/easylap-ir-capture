#include "decoder.h"

#include <math.h>
#include <string.h>

static const float kCellUs = 10.0f;
static const float kByteUs = 100.0f;
static const uint8_t kMaxPulses = 40;

uint8_t crc8(const uint8_t* data, size_t len) {
  uint8_t remainder = 0;
  for (size_t i = 0; i < len; i++) {
    remainder ^= data[i];
    for (uint8_t bit = 0; bit < 8; bit++) {
      if (remainder & 0x80) {
        remainder = (uint8_t)((remainder << 1) ^ 0x07);
      } else {
        remainder = (uint8_t)(remainder << 1);
      }
    }
  }
  return remainder;
}

static uint8_t oddParityPulse(uint8_t value) {
  uint8_t parity = 1;
  uint8_t extract = value;
  while (extract) {
    parity ^= (uint8_t)(extract & 1);
    extract >>= 1;
  }
  return parity;
}

static uint16_t pulseStartsUs(const uint8_t* levels, const uint16_t* durations, uint16_t runCount,
                              uint32_t tickHz, float* starts, uint16_t maxStarts) {
  float tUs = 0.0f;
  uint16_t count = 0;
  for (uint16_t i = 0; i < runCount; i++) {
    const float durUs = (1000000.0f * (float)durations[i]) / (float)tickHz;
    if (levels[i] == 0) {
      if (count >= maxStarts) {
        return count;
      }
      starts[count++] = tUs;
    }
    tUs += durUs;
  }
  return count;
}

static bool mapByte(const float* starts, uint16_t pulseCount, float originUs, char window[11],
                    uint16_t* hits) {
  memset(window, '0', 10);
  window[10] = 0;
  *hits = 0;
  for (uint16_t i = 0; i < pulseCount; i++) {
    const float rel = starts[i] - originUs;
    if (rel < -2.5f || rel > 97.5f) {
      continue;
    }
    int idx = (int)lroundf(rel / kCellUs);
    if (idx < 0 || idx > 9) {
      continue;
    }
    if (window[idx] == '0') {
      (*hits)++;
    }
    window[idx] = '1';
  }
  return window[0] == '1' && *hits > 0;
}

static bool decodeMapped(const char chunks[4][11], DecodeResult& out) {
  uint8_t values[4];
  for (uint8_t b = 0; b < 4; b++) {
    if (chunks[b][0] != '1') {
      out.reason = "start";
      return false;
    }
    uint8_t value = 0;
    for (uint8_t bit = 0; bit < 8; bit++) {
      const bool pulse = chunks[b][bit + 1] == '1';
      value = (uint8_t)((value << 1) | (pulse ? 0 : 1));
    }
    const bool parityPulse = chunks[b][9] == '1';
    if (parityPulse != (oddParityPulse(value) != 0)) {
      out.reason = "parity";
      return false;
    }
    values[b] = value;
  }

  memcpy(out.bytes, values, 4);
  out.id = (uint32_t)values[0] | ((uint32_t)values[1] << 8) | ((uint32_t)values[2] << 16);
  if (crc8(values, 3) != values[3]) {
    out.reason = "crc";
    return false;
  }
  out.ok = true;
  out.reason = "ok";
  return true;
}

DecodeResult decodeRuns(const uint8_t* levels, const uint16_t* durations, uint16_t runCount,
                        uint32_t tickHz) {
  DecodeResult out;
  out.ok = false;
  out.id = 0;
  memset(out.bytes, 0, sizeof(out.bytes));
  out.reason = "short";

  float starts[kMaxPulses];
  const uint16_t pulseCount = pulseStartsUs(levels, durations, runCount, tickHz, starts, kMaxPulses);
  if (pulseCount < 8 || pulseCount > kMaxPulses) {
    out.reason = "pulses";
    return out;
  }

  const float base = starts[0];
  for (uint16_t i = 0; i < pulseCount; i++) {
    starts[i] -= base;
  }

  const float slips[] = {0.0f, 3.0f, 4.0f, 5.0f, 6.0f};
  DecodeResult lastFail = out;
  for (float slip : slips) {
    char chunks[4][11];
    uint16_t mapped = 0;
    bool mappedOk = true;
    for (uint8_t b = 0; b < 4; b++) {
      uint16_t hits = 0;
      if (!mapByte(starts, pulseCount, b * (kByteUs + slip), chunks[b], &hits)) {
        mappedOk = false;
        break;
      }
      mapped = (uint16_t)(mapped + hits);
    }
    if (!mappedOk || mapped != pulseCount) {
      lastFail.reason = "map";
      continue;
    }
    DecodeResult candidate = out;
    if (decodeMapped(chunks, candidate)) {
      return candidate;
    }
    lastFail = candidate;
  }
  return lastFail;
}
