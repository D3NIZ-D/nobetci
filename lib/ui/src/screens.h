// Drawing and touch zones for every screen.
// Hardware independent: tools/render_screens.cpp renders PNGs with the same code.
#pragma once
#include <LovyanGFX.hpp>

#include "ble.h"
#include "camera.h"
#include "deauth.h"
#include "rogue.h"

namespace ui {

constexpr int W = 320, H = 240;
constexpr int ROWS = 4;  // rows per list page

enum class Screen : uint8_t { Home, Guard, WifiList, WifiDetail, Rogue, Ble, Cam, CamDetail, CamTest, CamGuide, Track, System, SdTest, Volt, Confirm, About };

enum class Hit : uint8_t {
  None, Back,
  Tile,           // index: 0..5
  Row,            // index: 0..ROWS-1
  Left, Middle, Right,  // bottom buttons
};
struct Touch {
  Hit hit = Hit::None;
  int index = 0;
};
Touch hitTest(Screen s, int x, int y);

struct Status {
  bool sd = false;
  int battery = -1;  // -1: measurement off
};

// Prepares the 4-bit palette canvas; the full screen takes only 38 KB.
bool prepareCanvas(LGFX_Sprite& c);

void drawHome(LGFX_Sprite& c, const Status& st);
void drawGuard(LGFX_Sprite& c, const Status& st, const core::DeauthDetector& d, uint8_t channel, bool locked);
void drawWifiList(LGFX_Sprite& c, const Status& st, const core::Ap* aps, int n, int page, bool scanning);
void drawWifiDetail(LGFX_Sprite& c, const Status& st, const core::Ap& ap, bool trusted);
void drawRogue(LGFX_Sprite& c, const Status& st, const core::Finding* f, int n, int page, bool scanning, int nTrusted);
void drawBle(LGFX_Sprite& c, const Status& st, const core::BleTable& t, int page, int spamCount, bool spam);
void drawCam(LGFX_Sprite& c, const Status& st, const core::CamDevice* d, int n, int page, uint8_t channel, int seconds);
void drawCamDetail(LGFX_Sprite& c, const Status& st, const core::CamDevice& d);
void drawCamTest(LGFX_Sprite& c, const Status& st, const core::MotionTest& t, uint32_t now);
constexpr int GUIDE_PAGES = 4;
void drawCamGuide(LGFX_Sprite& c, const Status& st, int page);
const char* camTitle(const core::CamDevice& d);
void camReasons(const core::CamDevice& d, char* out, int size);

struct TrackModel {
  char label[33];
  core::Mac mac;
  bool seen = false;
  int rssi = -100;
  int trend = 0;       // +1 getting closer, -1 moving away
  uint32_t ageMs = 0;  // since the last signal
};
void drawTrack(LGFX_Sprite& c, const Status& st, const TrackModel& m);

struct SystemModel {
  int brightness = 100;
  bool batteryOn = false;
  int trusted = 0;
};
void drawSystem(LGFX_Sprite& c, const Status& st, const SystemModel& m, int page);

enum class SdState : uint8_t { Idle, NoCard, Unreadable, Formatting, Running, Good, Bad, Full };
struct SdModel {
  SdState state = SdState::Idle;
  int progress = 0;
  uint32_t sizeMb = 0, freeMb = 0;
  int writeKBs = 0, readKBs = 0;
};
void drawSdTest(LGFX_Sprite& c, const Status& st, const SdModel& m);
// Voltage measured on IO35 through the 100K/100K divider (value before the divider).
void drawVolt(LGFX_Sprite& c, const Status& st, int millivolts);
void drawConfirm(LGFX_Sprite& c, const char* title, const char* line1, const char* line2, const char* yes);
void drawAbout(LGFX_Sprite& c, const Status& st, const char* version, const char* panel);

int pageCount(int n);

}  // namespace ui
