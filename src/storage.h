// Event log on SD, card test and persistent settings (flash).
#pragma once
#include "rogue.h"
#include "screens.h"

namespace storage {

void begin();
bool sdReady();  // the card is detected at boot or on the SD Card Test screen
void logEvent(const char* type, core::Severity sev, const char* detail);

using Progress = void (*)(const ui::SdModel&);
void sdTest(ui::SdModel& m, Progress cb);
bool sdFormat();

constexpr int MAX_TRUSTED = 16;
struct Settings {
  int brightness = 100;
  bool battery = false;
  bool calibrated = false;
  uint16_t cal[8] = {};
};
extern Settings settings;
void saveSettings();

int trustedCount();
const core::TrustedAp* trusted();
bool isTrusted(const core::Ap& a);
bool addTrusted(const core::Ap& a);  // false when the list is full
void removeTrusted(const core::Ap& a);
void clearTrusted();

}  // namespace storage
