// Passive Bluetooth LE listening (sends no scan requests).
#pragma once
#include "ble.h"

namespace radio {

struct BleEvent {
  core::Mac addr;
  core::BleInfo info;
  int8_t rssi;
};
bool bleOn();
void bleOff();
bool nextBle(BleEvent& e);

}  // namespace radio
