#include "easylap_packets.h"

uint8_t easylapChecksum(const uint8_t* packet, uint8_t len) {
  uint16_t sum = 0;
  for (uint8_t i = 2; i < len; i++) {
    sum = (uint16_t)(sum + packet[i]);
  }
  return (uint8_t)sum;
}

void easylapBuildPass(uint8_t out[kEasyLapPassLen], uint32_t transponder, uint32_t timeMs,
                      uint8_t hits, uint8_t strength) {
  out[0] = kEasyLapPassLen;
  out[2] = 0x84;
  out[3] = (uint8_t)(transponder & 0xFF);
  out[4] = (uint8_t)((transponder >> 8) & 0xFF);
  out[5] = (uint8_t)((transponder >> 16) & 0xFF);
  out[6] = 0x00;
  out[7] = (uint8_t)(timeMs & 0xFF);
  out[8] = (uint8_t)((timeMs >> 8) & 0xFF);
  out[9] = (uint8_t)((timeMs >> 16) & 0xFF);
  out[10] = (uint8_t)((timeMs >> 24) & 0xFF);
  out[11] = hits;
  out[12] = strength;
  out[1] = easylapChecksum(out, kEasyLapPassLen);
}

void easylapBuildTime(uint8_t out[kEasyLapTimeLen], uint32_t timeMs) {
  out[0] = kEasyLapTimeLen;
  out[2] = 0x83;
  out[3] = (uint8_t)(timeMs & 0xFF);
  out[4] = (uint8_t)((timeMs >> 8) & 0xFF);
  out[5] = (uint8_t)((timeMs >> 16) & 0xFF);
  out[6] = (uint8_t)((timeMs >> 24) & 0xFF);
  out[7] = 0x14;
  out[8] = 0xD0;
  out[9] = 0x01;
  out[10] = 0x02;
  out[1] = easylapChecksum(out, kEasyLapTimeLen);
}
