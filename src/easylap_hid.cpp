#include "easylap_hid.h"

#if SOC_USB_OTG_SUPPORTED

#include <string.h>

#include "FS.h"
#include "USB.h"
#include "USBHID.h"
#include "easylap_packets.h"

static const uint16_t kVid = 0x10C4;
static const uint16_t kPid = 0x86B9;
static const uint32_t kHeartbeatMs = 1000;
static const uint8_t kQueueDepth = 8;

class EasyLapHidDevice : public USBHIDDevice {
 public:
  USBHID hid;

  uint16_t descriptorLen = 0;
  uint8_t descriptor[1024];

  bool uartEnabled = false;
  uint8_t uartConfig[8] = {0x00, 0x00, 0x96, 0x00, 0x00, 0x00, 0x03, 0x00};

  uint8_t queue[kQueueDepth][13];
  uint8_t queueLen[kQueueDepth];
  uint8_t queueHead = 0;
  uint8_t queueTail = 0;
  uint8_t queueUsed = 0;

  uint8_t hostBuf[64];
  uint8_t hostLen = 0;

  void buildDescriptor() {
    descriptorLen = 0;
    auto add = [&](uint8_t b) {
      if (descriptorLen < sizeof(descriptor)) {
        descriptor[descriptorLen++] = b;
      }
    };

    add(0x06);
    add(0x00);
    add(0xFF);  // Usage Page (Vendor)
    add(0x09);
    add(0x01);
    add(0xA1);
    add(0x01);  // Collection (Application)
    add(0x15);
    add(0x00);
    add(0x26);
    add(0xFF);
    add(0x00);
    add(0x75);
    add(0x08);

    // The HID parser used by Arduino keeps at most 64 reports. The packets
    // we send are 1, 11, or 13 bytes, so those report IDs are enough.
    for (uint8_t id = 1; id <= 13; id++) {
      add(0x85);
      add(id);
      add(0x95);
      add(id);
      add(0x09);
      add(0x01);
      add(0x81);
      add(0x02);  // Input
      add(0x91);
      add(0x02);  // Output
    }

    auto feature = [&](uint8_t id, uint8_t count) {
      add(0x85);
      add(id);
      add(0x95);
      add(count);
      add(0x09);
      add(0x01);
      add(0xB1);
      add(0x02);
    };
    feature(0x41, 1);
    feature(0x42, 6);
    feature(0x43, 1);
    feature(0x46, 2);
    feature(0x50, 8);

    add(0xC0);
  }

  uint16_t _onGetDescriptor(uint8_t* buffer) override {
    memcpy(buffer, descriptor, descriptorLen);
    return descriptorLen;
  }

  uint16_t _onGetFeature(uint8_t report_id, uint8_t* buffer, uint16_t len) override {
    if (report_id == 0x41 && len >= 1) {
      buffer[0] = uartEnabled ? 0x01 : 0x00;
      return 1;
    }
    if (report_id == 0x42 && len >= 6) {
      memset(buffer, 0, 6);
      return 6;
    }
    if (report_id == 0x46 && len >= 2) {
      buffer[0] = 0x0A;
      buffer[1] = 0x01;
      return 2;
    }
    if (report_id == 0x50 && len >= 8) {
      memcpy(buffer, uartConfig, 8);
      return 8;
    }
    return 0;
  }

  void _onSetFeature(uint8_t report_id, const uint8_t* buffer, uint16_t len) override {
    if (report_id >= 0x01 && report_id <= 0x3F) {
      onHostUart(buffer, (uint8_t)((len < report_id) ? len : report_id));
      return;
    }
    if (report_id == 0x41 && len >= 1) {
      uartEnabled = buffer[0] == 0x01;
      if (!uartEnabled) {
        queueUsed = 0;
        queueHead = 0;
        queueTail = 0;
      }
      return;
    }
    if (report_id == 0x43) {
      queueUsed = 0;
      queueHead = 0;
      queueTail = 0;
      hostLen = 0;
      return;
    }
    if (report_id == 0x50 && len >= 8) {
      memcpy(uartConfig, buffer, 8);
    }
  }

  void onHostUart(const uint8_t* data, uint8_t len) {
    for (uint8_t i = 0; i < len; i++) {
      if (hostLen < sizeof(hostBuf)) {
        hostBuf[hostLen++] = data[i];
      }
    }
    // Serial EasyLap init is 03 B9 01 and replies 00. The website does not send
    // this, but other host software does.
    if (hostLen >= 3 && hostBuf[0] == 0x03 && hostBuf[1] == 0xB9 && hostBuf[2] == 0x01) {
      uint8_t ack = 0x00;
      enqueue(&ack, 1);
      hostLen = 0;
    } else if (hostLen > 8) {
      hostLen = 0;
    }
  }

  bool enqueue(const uint8_t* data, uint8_t len) {
    if (len == 0 || len > 13 || queueUsed >= kQueueDepth) {
      return false;
    }
    memcpy(queue[queueTail], data, len);
    queueLen[queueTail] = len;
    queueTail = (uint8_t)((queueTail + 1) % kQueueDepth);
    queueUsed++;
    return true;
  }

  void flushQueue() {
    if (!uartEnabled) {
      return;
    }
    while (queueUsed > 0 && hid.ready()) {
      const uint8_t len = queueLen[queueHead];
      if (!hid.SendReport(len, queue[queueHead], len, 20)) {
        break;
      }
      queueHead = (uint8_t)((queueHead + 1) % kQueueDepth);
      queueUsed--;
    }
  }
};

static EasyLapHidDevice gDevice;
EasyLapHid gEasyLapHid;
static uint32_t gLastHeartbeatMs = 0;
static bool gHidStarted = false;

void EasyLapHid::begin() {
  gDevice.buildDescriptor();
  USB.VID(kVid);
  USB.PID(kPid);
  USB.manufacturerName("Silicon Laboratories");
  USB.productName("EasyLap");
  USB.serialNumber("0001");
  gDevice.hid.addDevice(&gDevice, gDevice.descriptorLen);
  gDevice.hid.begin();
  USB.begin();
  gHidStarted = true;
  gLastHeartbeatMs = millis();
}

void EasyLapHid::tick() {
  if (!gHidStarted) {
    return;
  }
  const uint32_t now = millis();
  if (gDevice.uartEnabled && (now - gLastHeartbeatMs) >= kHeartbeatMs) {
    uint8_t packet[kEasyLapTimeLen];
    easylapBuildTime(packet, now);
    gDevice.enqueue(packet, kEasyLapTimeLen);
    gLastHeartbeatMs = now;
  }
  gDevice.flushQueue();
}

void EasyLapHid::onPass(uint32_t transponder, uint32_t timeMs, uint8_t hits) {
  uint8_t packet[kEasyLapPassLen];
  easylapBuildPass(packet, transponder, timeMs, hits, 0xF9);
  gDevice.enqueue(packet, kEasyLapPassLen);
}

bool EasyLapHid::uartEnabled() const {
  return gDevice.uartEnabled;
}

#endif
