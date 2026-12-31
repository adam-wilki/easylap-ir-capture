#pragma once

#include <Arduino.h>

// DOIT ESP32 DEVKIT V1 uses D27. ESP32-S3 native-USB boards use GPIO4.
// Change this if the yellow RXD wire is moved.
#if defined(CONFIG_IDF_TARGET_ESP32S3)
static const int kRxGpio = 4;
static const char kBoardName[] = "esp32-s3-devkitc-1";
static const char kFirmwareVersion[] = "0.3.0-hid";
#else
static const int kRxGpio = 27;
static const char kBoardName[] = "esp32doit-devkit-v1";
static const char kFirmwareVersion[] = "0.2.1-listen";
#endif

static const uint32_t kSerialBaud = 115200;

// 10 MHz => 0.1 us per tick. Classic ESP32 RMT supports this.
static const uint32_t kRmtTickHz = 10000000;

// End a capture after this much idle time. Shorter than the hypothesised
// 1-4.5 ms packet gap, longer than in-packet spaces. Tune after real logs.
static const uint32_t kIdleStopUs = 700;

// 0 disables the glitch filter for the first capture. Never set this near
// the hypothesised ~2 us optical pulses.
static const uint32_t kFilterUs = 0;

// Classic ESP32 has 8 shared RMT memory blocks. Four RX blocks give headroom
// for one burst without assuming a 44-cell frame.
static const uint8_t kRmtMemBlocks = 4;

static const uint8_t kQueueDepth = 6;
static const uint16_t kMaxRuns = 512;

static const char kFirmwareName[] = "easylap-ir-capture";
