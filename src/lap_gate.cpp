#include "lap_gate.h"

#include <string.h>

LapGate::LapGate(uint32_t holdoffMs) : holdoffMs_(holdoffMs) {
  memset(slots_, 0, sizeof(slots_));
}

LapGate::Slot* LapGate::find(uint32_t id) {
  for (uint8_t i = 0; i < kSlots; i++) {
    if (slots_[i].used && slots_[i].id == id) {
      return &slots_[i];
    }
  }
  return nullptr;
}

LapGate::Slot* LapGate::alloc(uint32_t id, uint32_t nowMs) {
  Slot* freeSlot = nullptr;
  Slot* oldest = &slots_[0];
  for (uint8_t i = 0; i < kSlots; i++) {
    if (!slots_[i].used && freeSlot == nullptr) {
      freeSlot = &slots_[i];
    }
    if (slots_[i].lastMs < oldest->lastMs) {
      oldest = &slots_[i];
    }
  }
  Slot* slot = freeSlot ? freeSlot : oldest;
  slot->used = true;
  slot->inPass = false;
  slot->id = id;
  slot->firstMs = nowMs;
  slot->lastMs = nowMs;
  slot->hits = 0;
  return slot;
}

LapPass LapGate::onDecode(uint32_t transponder, uint32_t nowMs) {
  tick(nowMs);
  Slot* slot = find(transponder);
  if (slot == nullptr) {
    slot = alloc(transponder, nowMs);
  }

  LapPass pass;
  pass.emit = false;
  pass.transponder = transponder;
  pass.timeMs = nowMs;
  pass.hits = 1;

  if (!slot->inPass) {
    slot->inPass = true;
    slot->firstMs = nowMs;
    slot->hits = 1;
    pass.emit = true;
    pass.timeMs = nowMs;
    pass.hits = 1;
  } else if (slot->hits < 255) {
    slot->hits++;
    pass.hits = slot->hits;
  } else {
    pass.hits = slot->hits;
  }
  slot->lastMs = nowMs;
  return pass;
}

void LapGate::tick(uint32_t nowMs) {
  for (uint8_t i = 0; i < kSlots; i++) {
    if (slots_[i].used && slots_[i].inPass && (nowMs - slots_[i].lastMs) >= holdoffMs_) {
      slots_[i].inPass = false;
    }
  }
}
