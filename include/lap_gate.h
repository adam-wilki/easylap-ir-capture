#pragma once

#include <Arduino.h>

struct LapPass {
  bool emit;
  uint32_t transponder;
  uint32_t timeMs;
  uint8_t hits;
};

class LapGate {
 public:
  explicit LapGate(uint32_t holdoffMs = 400);

  LapPass onDecode(uint32_t transponder, uint32_t nowMs);
  void tick(uint32_t nowMs);

 private:
  static const uint8_t kSlots = 8;

  struct Slot {
    bool used;
    bool inPass;
    uint32_t id;
    uint32_t firstMs;
    uint32_t lastMs;
    uint8_t hits;
  };

  Slot slots_[kSlots];
  uint32_t holdoffMs_;

  Slot* find(uint32_t id);
  Slot* alloc(uint32_t id, uint32_t nowMs);
};
