// Runs the device's drawing code on a PC and renders screenshots with sample data.
// Usage: tools/render_screens.sh
#include <cstdio>
#include <cstring>
#include <string>

#include "screens.h"
using namespace core;

static std::string dir;
static void save(LGFX_Sprite& c, const char* name) {
  FILE* f = fopen((dir + "/" + name + ".ppm").c_str(), "wb");
  fprintf(f, "P6 %d %d 255\n", ui::W, ui::H);
  for (int y = 0; y < ui::H; y++)
    for (int x = 0; x < ui::W; x++) {
      const auto p = c.readPixelRGB(x, y);
      fputc(p.R8(), f); fputc(p.G8(), f); fputc(p.B8(), f);
    }
  fclose(f);
}
static Mac mac(uint8_t a, uint8_t b, uint8_t c, uint8_t l) { return Mac{{a, b, c, 0x10, 0x2A, l}}; }
static Ap ap(const char* s, uint8_t l, uint8_t ch, int8_t r, Security sec) {
  Ap a{}; strncpy(a.ssid, s, 32); a.bssid = mac(0x02, 0x11, 0x22, l); a.channel = ch; a.rssi = r; a.sec = sec; return a;
}

int main(int argc, char** argv) {
  dir = argc > 1 ? argv[1] : ".";
  LGFX_Sprite c;
  if (!ui::prepareCanvas(c)) return 1;
  ui::Status st{true, 82};
  ui::drawHome(c, st); save(c, "home");

  DeauthDetector d;
  d.tick(1000); d.tick(60000);
  ui::drawGuard(c, st, d, 7, false); save(c, "watch_quiet");
  Frame f{}; f.type = FrameType::Mgmt; f.subtype = SUB_DEAUTH; memset(f.dst.b, 255, 6);
  f.src = f.bssid = mac(0x02, 0x11, 0x22, 0x01); f.reason = 7;
  const int rate[] = {1, 0, 0, 0, 0, 2, 0, 0, 0, 0, 0, 6, 14, 31, 42, 38, 45, 40, 36, 44, 47, 39, 41, 43};
  for (int s = 0; s < 24; s++) { d.tick(76000 + s * 1000); for (int i = 0; i < rate[s]; i++) d.add(76000 + s * 1000, f, -48, 6); }
  ui::drawGuard(c, st, d, 6, false); save(c, "watch_alarm");

  Ap aps[] = {ap("HomeNet", 1, 6, -47, Security::Wpa2), ap("Coffee Shop Guest Very Long Name", 2, 1, -63, Security::Open),
              ap("OFFICE-INTERNAL", 3, 11, -71, Security::Wpa3), ap("", 4, 13, -84, Security::Wpa2), ap("x", 5, 1, -90, Security::Wpa2)};
  sanitize(aps[1].ssid, strlen(aps[1].ssid), aps[1].ssid, 33);
  ui::drawWifiList(c, st, aps, 5, 0, false); save(c, "networks");
  ui::drawWifiList(c, st, aps, 0, 0, true); save(c, "networks_empty");
  ui::drawWifiDetail(c, st, aps[0], true); save(c, "network_details");

  TrustedAp tr[] = {{"HomeNet", aps[0].bssid, Security::Wpa2}};
  Ap bad[] = {aps[0], ap("HomeNet", 9, 6, -39, Security::Open), ap("HomeNet", 8, 11, -70, Security::Wpa2)};
  Finding fi[8];
  const int nf = findRogues(bad, 3, tr, 1, fi, 8);
  ui::drawRogue(c, st, fi, nf, 0, false, 1); save(c, "evil_twin");
  ui::drawRogue(c, st, fi, 0, 0, false, 0); save(c, "evil_twin_empty");

  BleTable t;
  BleInfo tag{BleKind::AppleFindMy, ""}, ear{BleKind::PopupFastPair, "Earbuds Pro"}, w{BleKind::Other, "Smart Watch"}, o{BleKind::Other, ""};
  t.upsert(0, mac(0xD2, 1, 2, 3), tag, -58); t.upsert(754000, mac(0xD2, 1, 2, 3), tag, -58);
  t.upsert(700000, mac(0x6A, 1, 2, 4), ear, -51); t.upsert(720000, mac(0x6A, 9, 2, 5), w, -66);
  t.upsert(730000, mac(0x4A, 9, 2, 5), o, -80); t.upsert(730000, mac(0x4B, 9, 2, 5), o, -88); t.sort();
  ui::drawBle(c, st, t, 0, 0, false); save(c, "bluetooth");
  ui::drawBle(c, st, t, 0, 37, true); save(c, "bluetooth_spam");

  CamDevice cd[4] = {};
  ui::drawCam(c, st, cd, 0, 0, 4, 47); save(c, "camera_empty");
  cd[0].mac = mac(0x24, 0x0A, 0xC4, 7); cd[0].oui = {OuiClass::Module, "Espressif"}; cd[0].rssi = -52; cd[0].channel = 6; cd[0].hist = 0x3F; cd[0].rate = 86; cd[0].test = CamTest::Reacts;
  cd[1].mac = mac(0x02, 0x33, 0x44, 1); strcpy(cd[1].ssid, "MV012345678"); cd[1].rssi = -58; cd[1].ap = true;
  cd[2].mac = mac(0x00, 0x33, 0x44, 1); cd[2].rssi = -71; cd[2].hist = 0x3F; cd[2].rate = 41;
  cd[3].mac = mac(0x12, 0x33, 0x44, 1); cd[3].rssi = -49; cd[3].hist = 0x3F; cd[3].rate = 120;
  ui::drawCam(c, st, cd, 4, 0, 4, 214); save(c, "camera");
  ui::drawCamDetail(c, st, cd[0]); save(c, "camera_details");
  ui::drawCamDetail(c, st, cd[2]); save(c, "camera_details2");
  auto run = [](MotionTest& t, const int* k, uint32_t until) { t.start(0); for (uint32_t i = 0; i < until; i += 10) { const int p = t.phase(i); if (p >= 0 && p < 6) t.add(i, k[p] * 10); } };
  const int yes[6] = {38, 82, 41, 77, 36, 90}, no[6] = {50, 52, 49, 51, 50, 50}, few[6] = {0, 1, 0, 0, 1, 0};
  MotionTest mt;
  run(mt, yes, 1000); ui::drawCamTest(c, st, mt, 1000); save(c, "motion_ready");
  run(mt, yes, 20000); ui::drawCamTest(c, st, mt, 20000); save(c, "motion_still");
  run(mt, yes, 28000); ui::drawCamTest(c, st, mt, 28000); save(c, "motion_move");
  run(mt, yes, 46000); ui::drawCamTest(c, st, mt, 46000); save(c, "motion_reacts");
  run(mt, no, 46000); ui::drawCamTest(c, st, mt, 46000); save(c, "motion_no_reaction");
  run(mt, few, 46000); ui::drawCamTest(c, st, mt, 46000); save(c, "motion_no_data");
  for (int i = 0; i < ui::GUIDE_PAGES; i++) { ui::drawCamGuide(c, st, i); save(c, ("guide" + std::to_string(i + 1)).c_str()); }

  ui::TrackModel m; strcpy(m.label, "Hikvision"); m.mac = mac(0x44, 0x19, 0xB6, 7);
  ui::drawTrack(c, st, m); save(c, "locate_waiting");
  m.seen = true; m.rssi = -52; m.trend = 1; m.ageMs = 100;
  ui::drawTrack(c, st, m); save(c, "locate");

  ui::SystemModel s{70, false, 1};
  ui::drawSystem(c, st, s, 0); save(c, "system");
  ui::drawSystem(c, st, s, 1); save(c, "system2");
  ui::SdModel sd; ui::drawSdTest(c, st, sd); save(c, "sd_start");
  sd.state = ui::SdState::NoCard; ui::drawSdTest(c, st, sd); save(c, "sd_missing");
  sd.state = ui::SdState::Formatting; ui::drawSdTest(c, st, sd); save(c, "sd_format");
  sd.state = ui::SdState::Running; sd.progress = 45; ui::drawSdTest(c, st, sd); save(c, "sd_running");
  sd = {ui::SdState::Good, 100, 7580, 7412, 612, 904}; ui::drawSdTest(c, st, sd); save(c, "sd_good");
  sd.state = ui::SdState::Bad; ui::drawSdTest(c, st, sd); save(c, "sd_bad");
  ui::drawVolt(c, st, 4620); save(c, "volt_low");
  ui::drawVolt(c, st, 5040); save(c, "volt_ok");
  ui::drawVolt(c, st, 6240); save(c, "volt_high");
  ui::drawVolt(c, st, 90); save(c, "volt_none");
  ui::drawConfirm(c, "Format the card?", "Everything is erased, event logs included.", "This cannot be undone.", "Erase all"); save(c, "confirm");
  ui::drawAbout(c, st, "0.3.0", "ILI9341"); save(c, "about");

  // Do the touch zones match the drawing?
  using namespace ui;
  auto ok = [](bool v) { if (!v) { puts("touch zone error"); exit(1); } };
  ok(hitTest(Screen::Home, 50, 80).index == 0 && hitTest(Screen::Home, 270, 200).index == 5);
  ok(hitTest(Screen::Guard, 10, 10).hit == Hit::Back && hitTest(Screen::Guard, 160, 215).hit == Hit::Middle);
  ok(hitTest(Screen::WifiList, 100, 34 + 41 * 3 + 5).index == 3 && hitTest(Screen::Confirm, 10, 10).hit == Hit::None);
  ok(hitTest(Screen::Confirm, 50, 215).hit == Hit::Left && hitTest(Screen::Confirm, 264, 215).hit == Hit::Right);
  ok(hitTest(Screen::Home, -1, 500).hit == Hit::None);
  puts("screens rendered");
}
