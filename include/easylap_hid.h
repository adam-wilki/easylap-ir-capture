#pragma once

#include <Arduino.h>
#include "soc/soc_caps.h"

#if SOC_USB_OTG_SUPPORTED

class EasyLapHid {
 public:
  void begin();
  void tick();
  void onPass(uint32_t transponder, uint32_t timeMs, uint8_t hits);
  bool uartEnabled() const;
};

extern EasyLapHid gEasyLapHid;

#endif
