#include <Arduino.h>
#include <string.h>

#include "board_config.h"
#include "decoder.h"
#include "esp32-hal-rmt.h"
#include "lap_gate.h"
#include "soc/soc_caps.h"
#if SOC_USB_OTG_SUPPORTED
#include "easylap_hid.h"
#endif

struct FrameCapture {
  uint32_t index;
  uint32_t timestampUs;
  uint16_t runCount;
  uint16_t symbolCount;
  bool truncated;
  uint8_t levels[kMaxRuns];
  uint16_t durations[kMaxRuns];
};

static const size_t kMaxSymbols =
    static_cast<size_t>(kRmtMemBlocks) * RMT_SYMBOLS_PER_CHANNEL_BLOCK;

static const size_t kRxBufSymbols = 256;
static rmt_data_t gRxBuf[2][kRxBufSymbols];
static size_t gRxCount[2] = {0, 0};
static uint8_t gRxSlot = 0;

static FrameCapture gQueue[kQueueDepth];
static uint8_t gQueueHead = 0;
static uint8_t gQueueTail = 0;
static uint8_t gQueueUsed = 0;

static uint32_t gTickHz = kRmtTickHz;
static uint32_t gIdleStopUs = kIdleStopUs;
static uint32_t gFilterUs = kFilterUs;
static uint32_t gNextFrameIndex = 0;
static uint32_t gCaptured = 0;
static uint32_t gDropped = 0;
static uint32_t gTruncated = 0;
static uint32_t gPrinted = 0;
static uint32_t gCaptureLimit = 0;
static uint32_t gCaptureUntilMs = 0;
static bool gCapturing = false;
static bool gDecodeMode = false;
static bool gQuietListen = false;
static uint32_t gDecodedOk = 0;
static uint32_t gDecodedReject = 0;
static bool gRmtReady = false;
static char gCmd[64];
static uint8_t gCmdLen = 0;
static LapGate gLapGate(400);

static uint32_t usToTicks(uint32_t us) {
  return (uint32_t)(((uint64_t)us * gTickHz) / 1000000ULL);
}

static uint16_t idleTicksClamped() {
  uint32_t ticks = usToTicks(gIdleStopUs);
  if (ticks < 1) {
    ticks = 1;
  }
  // Arduino HAL idle threshold is 16-bit ticks. Keep it below the 15-bit
  // per-level duration limit so a long space ends the frame first.
  if (ticks > 30000) {
    ticks = 30000;
  }
  return (uint16_t)ticks;
}

static uint8_t filterTicksClamped() {
  uint32_t ticks = usToTicks(gFilterUs);
  if (ticks > 255) {
    ticks = 255;
  }
  return (uint8_t)ticks;
}

static bool queuePush(const FrameCapture& frame) {
  if (gQueueUsed >= kQueueDepth) {
    gDropped++;
    return false;
  }
  gQueue[gQueueTail] = frame;
  gQueueTail = (uint8_t)((gQueueTail + 1) % kQueueDepth);
  gQueueUsed++;
  return true;
}

static bool queuePop(FrameCapture& frame) {
  if (gQueueUsed == 0) {
    return false;
  }
  frame = gQueue[gQueueHead];
  gQueueHead = (uint8_t)((gQueueHead + 1) % kQueueDepth);
  gQueueUsed--;
  return true;
}

static void printSession() {
  Serial.printf(
      "{\"type\":\"session\",\"firmware\":\"%s\",\"version\":\"%s\",\"board\":\"%s\","
      "\"rx_gpio\":%d,\"tick_hz\":%lu,\"idle_stop_us\":%lu,\"filter_us\":%lu,"
      "\"rmt_symbols\":%u,\"time_origin\":\"boot\",\"timestamp_kind\":\"rx_complete_approx\","
      "\"notes\":\"Locked decoder: 10 us cells, pulse=0, CRC-8 poly 0x07.\"}\n",
      kFirmwareName, kFirmwareVersion, kBoardName, kRxGpio, (unsigned long)gTickHz,
      (unsigned long)gIdleStopUs, (unsigned long)gFilterUs, (unsigned)kMaxSymbols);
}

static void printSummary() {
  Serial.printf(
      "{\"type\":\"summary\",\"captured\":%lu,\"printed\":%lu,\"dropped\":%lu,"
      "\"truncated\":%lu,\"queued\":%u,\"capturing\":%s}\n",
      (unsigned long)gCaptured, (unsigned long)gPrinted, (unsigned long)gDropped,
      (unsigned long)gTruncated, (unsigned)gQueueUsed, gCapturing ? "true" : "false");
}

static void printDecoded(const FrameCapture& frame) {
  const DecodeResult decoded =
      decodeRuns(frame.levels, frame.durations, frame.runCount, gTickHz);
  if (!decoded.ok) {
    gDecodedReject++;
    if (!gQuietListen) {
      Serial.printf(
          "{\"type\":\"reject\",\"index\":%lu,\"timestamp_us\":%lu,\"reason\":\"%s\"}\n",
          (unsigned long)frame.index, (unsigned long)frame.timestampUs, decoded.reason);
    }
    return;
  }
  gDecodedOk++;
  const uint32_t nowMs = millis();
  const LapPass pass = gLapGate.onDecode(decoded.id, nowMs);
#if SOC_USB_OTG_SUPPORTED
  if (pass.emit) {
    gEasyLapHid.onPass(pass.transponder, pass.timeMs, pass.hits);
  }
#endif
  if (!gQuietListen || pass.emit) {
    Serial.printf(
        "{\"type\":\"id\",\"index\":%lu,\"timestamp_us\":%lu,\"id\":%lu,\"id_hex\":\"0x%06lX\","
        "\"crc\":\"0x%02X\",\"crc_ok\":true,\"pass\":%s}\n",
        (unsigned long)frame.index, (unsigned long)frame.timestampUs,
        (unsigned long)decoded.id, (unsigned long)decoded.id, decoded.bytes[3],
        pass.emit ? "true" : "false");
  }
}

static void printFrame(const FrameCapture& frame) {
  Serial.printf(
      "{\"type\":\"frame\",\"index\":%lu,\"timestamp_us\":%lu,"
      "\"timestamp_kind\":\"rx_complete_approx\",\"symbols\":%u,\"truncated\":%s,\"runs\":[",
      (unsigned long)frame.index, (unsigned long)frame.timestampUs,
      (unsigned)frame.symbolCount, frame.truncated ? "true" : "false");
  for (uint16_t i = 0; i < frame.runCount; i++) {
    if (i) {
      Serial.print(',');
    }
    Serial.printf("[%u,%u]", (unsigned)frame.levels[i], (unsigned)frame.durations[i]);
  }
  Serial.println("]}");
}

static void symbolsToFrame(const rmt_data_t* symbols, size_t symbolCount, FrameCapture& frame) {
  frame.runCount = 0;
  frame.symbolCount = (uint16_t)symbolCount;
  frame.truncated = symbolCount >= kMaxSymbols;
  for (size_t i = 0; i < symbolCount && frame.runCount < kMaxRuns; i++) {
    if (symbols[i].duration0 > 0 && frame.runCount < kMaxRuns) {
      frame.levels[frame.runCount] = symbols[i].level0 ? 1 : 0;
      frame.durations[frame.runCount] = symbols[i].duration0;
      frame.runCount++;
    }
    if (symbols[i].duration1 > 0 && frame.runCount < kMaxRuns) {
      frame.levels[frame.runCount] = symbols[i].level1 ? 1 : 0;
      frame.durations[frame.runCount] = symbols[i].duration1;
      frame.runCount++;
    }
    if (symbols[i].duration0 == 0) {
      break;
    }
  }
  if (frame.runCount >= kMaxRuns) {
    frame.truncated = true;
  }
}

static bool armReceive() {
  gRxCount[gRxSlot] = kMaxSymbols;
  return rmtReadAsync(kRxGpio, gRxBuf[gRxSlot], &gRxCount[gRxSlot]);
}

static bool applyRxThresholds() {
  if (!rmtSetRxMaxThreshold(kRxGpio, idleTicksClamped())) {
    return false;
  }
  if (!rmtSetRxMinThreshold(kRxGpio, filterTicksClamped())) {
    return false;
  }
  return true;
}

static bool startRmt() {
  pinMode(kRxGpio, INPUT);
  if (!rmtInit(kRxGpio, RMT_RX_MODE, RMT_MEM_NUM_BLOCKS_4, gTickHz)) {
    Serial.println("{\"type\":\"error\",\"msg\":\"rmtInit failed\"}");
    return false;
  }
  if (!applyRxThresholds()) {
    Serial.println("{\"type\":\"error\",\"msg\":\"RMT threshold setup failed\"}");
    return false;
  }
  if (!armReceive()) {
    Serial.println("{\"type\":\"error\",\"msg\":\"rmtReadAsync failed\"}");
    return false;
  }
  gRmtReady = true;
  return true;
}

static void startCapture(uint32_t frames, uint32_t durationMs, bool decodeMode, bool quietListen) {
  gCaptured = 0;
  gDropped = 0;
  gTruncated = 0;
  gPrinted = 0;
  gDecodedOk = 0;
  gDecodedReject = 0;
  gNextFrameIndex = 0;
  gCaptureLimit = frames;
  gCaptureUntilMs = durationMs ? (millis() + durationMs) : 0;
  gDecodeMode = decodeMode;
  gQuietListen = quietListen;
  gCapturing = true;
  if (!quietListen) {
    printSession();
  }
}

static void stopCapture(const char* reason) {
  if (!gCapturing) {
    printSummary();
    return;
  }
  gCapturing = false;
  if (!gQuietListen) {
    Serial.printf("{\"type\":\"event\",\"msg\":\"capture_stopped\",\"reason\":\"%s\"}\n", reason);
    printSummary();
  }
  gQuietListen = false;
}

static void printHelp() {
  Serial.println("Commands:");
  Serial.println("  help                 show this list");
  Serial.println("  status               counters, GPIO idle level, settings");
  Serial.println("  level                current RX GPIO level");
  Serial.println("  capture <n>          print the next n raw frames, then stop");
  Serial.println("  capture_ms <ms>      print raw frames for a time window, then stop");
  Serial.println("  decode <n>           print the next n decoded IDs, then stop");
  Serial.println("  listen               keep decoding and print only valid IDs");
  Serial.println("  stop                 end the current capture");
  Serial.println("  idle <us>            set idle/frame-stop threshold");
  Serial.println("  filter <us>          set glitch filter; 0 disables it");
  Serial.println("  meta                 reprint session metadata");
}

static void printStatus() {
  Serial.printf(
      "{\"type\":\"status\",\"rx_gpio\":%d,\"idle_level\":%d,\"tick_hz\":%lu,"
      "\"idle_stop_us\":%lu,\"filter_us\":%lu,\"capturing\":%s,\"rmt_ready\":%s}\n",
      kRxGpio, digitalRead(kRxGpio), (unsigned long)gTickHz, (unsigned long)gIdleStopUs,
      (unsigned long)gFilterUs, gCapturing ? "true" : "false", gRmtReady ? "true" : "false");
  printSummary();
}

static void handleCommand(char* line) {
  while (*line == ' ') {
    line++;
  }
  if (*line == 0) {
    return;
  }

  if (!strcmp(line, "help") || !strcmp(line, "?")) {
    printHelp();
    return;
  }
  if (!strcmp(line, "status")) {
    printStatus();
    return;
  }
  if (!strcmp(line, "level")) {
    Serial.printf("{\"type\":\"level\",\"rx_gpio\":%d,\"idle_level\":%d}\n", kRxGpio,
                  digitalRead(kRxGpio));
    return;
  }
  if (!strcmp(line, "stop")) {
    stopCapture("user");
    return;
  }
  if (!strcmp(line, "meta")) {
    printSession();
    return;
  }

  unsigned long value = 0;
  if (sscanf(line, "capture %lu", &value) == 1) {
    if (value == 0) {
      Serial.println("{\"type\":\"error\",\"msg\":\"capture count must be > 0\"}");
      return;
    }
    startCapture((uint32_t)value, 0, false, false);
    return;
  }
  if (sscanf(line, "decode %lu", &value) == 1) {
    if (value == 0) {
      Serial.println("{\"type\":\"error\",\"msg\":\"decode count must be > 0\"}");
      return;
    }
    startCapture((uint32_t)value, 0, true, false);
    return;
  }
  if (!strcmp(line, "listen")) {
    startCapture(0, 0, true, true);
    return;
  }
  if (sscanf(line, "capture_ms %lu", &value) == 1) {
    if (value == 0) {
      Serial.println("{\"type\":\"error\",\"msg\":\"capture_ms must be > 0\"}");
      return;
    }
    startCapture(0, (uint32_t)value, false, false);
    return;
  }
  if (sscanf(line, "idle %lu", &value) == 1) {
    if (value < 50 || value > 3000) {
      Serial.println("{\"type\":\"error\",\"msg\":\"idle must be 50..3000 us\"}");
      return;
    }
    gIdleStopUs = (uint32_t)value;
    applyRxThresholds();
    Serial.printf("{\"type\":\"event\",\"msg\":\"idle_set\",\"idle_stop_us\":%lu}\n",
                  (unsigned long)gIdleStopUs);
    return;
  }
  if (sscanf(line, "filter %lu", &value) == 1) {
    if (value > 20) {
      Serial.println("{\"type\":\"error\",\"msg\":\"filter must be 0..20 us\"}");
      return;
    }
    gFilterUs = (uint32_t)value;
    applyRxThresholds();
    Serial.printf("{\"type\":\"event\",\"msg\":\"filter_set\",\"filter_us\":%lu}\n",
                  (unsigned long)gFilterUs);
    return;
  }

  Serial.println("{\"type\":\"error\",\"msg\":\"unknown command; type help\"}");
}

static void pollSerial() {
  while (Serial.available() > 0) {
    const char c = (char)Serial.read();
    if (c == '\r') {
      continue;
    }
    if (c == '\n') {
      gCmd[gCmdLen] = 0;
      handleCommand(gCmd);
      gCmdLen = 0;
      continue;
    }
    if (gCmdLen + 1 < sizeof(gCmd)) {
      gCmd[gCmdLen++] = c;
    }
  }
}

static void pollRmt() {
  if (!gRmtReady || !rmtReceiveCompleted(kRxGpio)) {
    return;
  }

  const uint8_t doneSlot = gRxSlot;
  const size_t symbolCount = gRxCount[doneSlot];
  const uint32_t timestampUs = micros();

  gRxSlot ^= 1;
  if (!armReceive()) {
    Serial.println("{\"type\":\"error\",\"msg\":\"rearm failed\"}");
    gRmtReady = false;
  }

  if (!gCapturing) {
    return;
  }

  FrameCapture frame;
  memset(&frame, 0, sizeof(frame));
  frame.index = gNextFrameIndex++;
  frame.timestampUs = timestampUs;
  symbolsToFrame(gRxBuf[doneSlot], symbolCount, frame);
  if (frame.truncated) {
    gTruncated++;
  }
  gCaptured++;
  queuePush(frame);

  if (gCaptureLimit && gCaptured >= gCaptureLimit) {
    // Keep capturing flag until queued frames are printed.
  }
}

static void drainQueue() {
  FrameCapture frame;
  while (queuePop(frame)) {
    if (gCapturing || gPrinted < gCaptured) {
      if (gDecodeMode) {
        printDecoded(frame);
      } else {
        printFrame(frame);
      }
      gPrinted++;
    }
  }

  if (!gCapturing) {
    return;
  }
  if (gCaptureLimit && gCaptured >= gCaptureLimit && gQueueUsed == 0) {
    stopCapture("frame_limit");
  } else if (gCaptureUntilMs && (int32_t)(millis() - gCaptureUntilMs) >= 0 && gQueueUsed == 0) {
    stopCapture("time_limit");
  }
}

void setup() {
#if SOC_USB_OTG_SUPPORTED
  gEasyLapHid.begin();
#endif
  Serial.begin(kSerialBaud);
  delay(300);
  Serial.println();
  Serial.printf("%s %s\n", kFirmwareName, kFirmwareVersion);
  Serial.printf("board=%s rx_gpio=%d tick_hz=%lu idle_stop_us=%lu filter_us=%lu idle_level=%d\n",
                kBoardName, kRxGpio, (unsigned long)gTickHz, (unsigned long)gIdleStopUs,
                (unsigned long)gFilterUs, digitalRead(kRxGpio));
  Serial.println("Decoder locked. Type help. Send decode <n> to print transponder IDs.");

  if (kMaxSymbols > kRxBufSymbols) {
    Serial.println("{\"type\":\"error\",\"msg\":\"RX buffer too small for configured RMT blocks\"}");
    return;
  }
  startRmt();
  printSession();
#if SOC_USB_OTG_SUPPORTED
  Serial.println("USB HID EasyLap decoder ready. Connect from the race-day page.");
  startCapture(0, 0, true, true);
#endif
}

void loop() {
  pollSerial();
  pollRmt();
  drainQueue();
  gLapGate.tick(millis());
#if SOC_USB_OTG_SUPPORTED
  gEasyLapHid.tick();
#endif
}
