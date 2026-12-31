#pragma once

#include <Arduino.h>

static const uint8_t kEasyLapPassLen = 13;
static const uint8_t kEasyLapTimeLen = 11;

uint8_t easylapChecksum(const uint8_t* packet, uint8_t len);
void easylapBuildPass(uint8_t out[kEasyLapPassLen], uint32_t transponder, uint32_t timeMs,
                      uint8_t hits, uint8_t strength);
void easylapBuildTime(uint8_t out[kEasyLapTimeLen], uint32_t timeMs);
