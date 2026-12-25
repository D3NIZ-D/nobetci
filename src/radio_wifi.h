// Passive Wi-Fi listening. Nothing in this file TRANSMITS frames.
#pragma once
#include "camera.h"
#include "frames.h"
#include "rogue.h"

namespace radio {

enum class Watch : uint8_t { Deauth, Cameras, Device };

struct Event {
  core::Frame frame;
  int8_t rssi;
  uint8_t channel;
};

bool wifiOn();
void wifiOff();

// Frame capture
void watchStart(Watch w, const core::Mac* target = nullptr);
void watchStop();
void setChannel(uint8_t ch);
bool nextEvent(Event& e);

// Camera search: measurements accumulate in the Wi-Fi task and are read safely from here.
void camClear();
void camEndVisit(uint32_t now, uint8_t ch, uint32_t dwellMs);
int camList(core::CamDevice* out, int maxOut);
void camLogged(const core::Mac& m, core::CamLevel l);
void camTested(const core::Mac& m, core::CamTest r);
// Watch::Device: bytes sent by the target since the last call
uint32_t takeBytes();

// Network list (from beacons only, no probe requests)
void scanStart();
// -1: running, >=0: number of networks (strongest first)
int scanResult(core::Ap* out, int maxOut);

}  // namespace radio
