#include "radio_ble.h"

#include <Arduino.h>
#include <NimBLEDevice.h>

namespace radio {

static QueueHandle_t queue = nullptr;
static bool on = false;

class Callbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* d) override {
    BleEvent e;
    const uint8_t* a = d->getAddress().getBase()->val;  // least significant byte first
    for (int i = 0; i < 6; i++) e.addr.b[i] = a[5 - i];
    const auto& p = d->getPayload();
    core::parseAdv(p.data(), p.size(), e.info);
    e.rssi = d->getRSSI();
    xQueueSend(queue, &e, 0);
  }
};
static Callbacks callbacks;

bool bleOn() {
  if (on) return true;
  if (!queue) queue = xQueueCreate(48, sizeof(BleEvent));
  if (!queue || !NimBLEDevice::init("")) return false;
  xQueueReset(queue);
  NimBLEScan* s = NimBLEDevice::getScan();
  s->setScanCallbacks(&callbacks, true);
  s->setActiveScan(false);
  s->setDuplicateFilter(0);
  s->setMaxResults(0);  // do not store results in the library, saves memory
  s->setInterval(100);
  s->setWindow(95);
  on = s->start(0, false, true);
  if (!on) NimBLEDevice::deinit(true);
  return on;
}

void bleOff() {
  if (!on) return;
  NimBLEDevice::getScan()->stop();
  NimBLEDevice::deinit(true);
  on = false;
}

bool nextBle(BleEvent& e) { return queue && xQueueReceive(queue, &e, 0) == pdTRUE; }

}  // namespace radio
