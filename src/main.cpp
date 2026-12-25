// Nöbetçi: a pocket-sized, passive wireless security monitor (ESP32-2432S028R / CYD)
#include <Arduino.h>

#include "board.h"
#include "display.h"
#include "radio_ble.h"
#include "radio_wifi.h"
#include "screens.h"
#include "storage.h"
#include "text.h"

using ui::Hit;
using ui::Screen;

static Screen screen = Screen::Home, prevScreen = Screen::Home;
static int page = 0;
static bool dirty = true;

static core::Ap aps[64];
static int nAps = 0;
static int selected = 0;
static bool scanning = false;
static uint32_t scanStartMs = 0;
static core::Finding findings[24];
static int nFindings = 0;

static core::DeauthDetector detector;
static core::ChannelPlanner planner;
static core::CamDevice cams[40];
static int nCams = 0, camPage = 0;
static core::CamDevice camSel;      // device shown on the detail screen
static core::MotionTest motion;
static bool motionSaved = false;
static uint8_t camCh = 1, camLock = 0;
static uint32_t camVisitMs = 0, camHeardMs = 0;  // total listening time
static constexpr uint32_t CAM_DWELL_MS = 500;
static core::BleTable bles;
static core::BleSpamDetector spam;
static bool spamLogged = false;

static ui::TrackModel track;
static bool trackBle = false;
static uint32_t trackLast = 0;
static float trackFast = 0, trackSlow = 0;

static ui::SdModel sd;
static int batteryPct = -1;
static int volts = 0;  // Voltmeter screen, millivolts

static ui::Status status() { return {storage::sdReady(), batteryPct}; }

static void led(bool r, bool g, bool b) {
  digitalWrite(board::LED_R, !r);
  digitalWrite(board::LED_G, !g);
  digitalWrite(board::LED_B, !b);
}

// ---- screen transitions: only one radio is on at a time (to save RAM) ----

static void go(Screen s, int p = 0);

static void startScan() {
  radio::scanStart();
  scanning = true;
  scanStartMs = millis();
  dirty = true;
}

static void leave(Screen s) {
  switch (s) {
    case Screen::Guard:
    case Screen::Cam:
    case Screen::CamDetail:
    case Screen::CamTest: radio::watchStop(); break;
    case Screen::Track: if (!trackBle) radio::watchStop(); break;
    default: break;
  }
  led(false, false, false);
}

static void enter(Screen s) {
  const bool needBle = s == Screen::Ble || (s == Screen::Track && trackBle);
  const bool needWifi = s == Screen::Guard || s == Screen::WifiList || s == Screen::WifiDetail || s == Screen::Rogue ||
                        s == Screen::Cam || s == Screen::CamDetail || s == Screen::CamTest || (s == Screen::Track && !trackBle);
  if (!needBle) radio::bleOff();
  if (!needWifi) radio::wifiOff();
  bool ok = true;
  if (needBle) ok = radio::bleOn();
  if (needWifi) ok = radio::wifiOn();
  if (!ok) Serial.printf("Radio failed to start, free heap: %u\n", unsigned(ESP.getFreeHeap()));

  const uint32_t now = millis();
  switch (s) {
    case Screen::Guard:
      detector.reset();
      planner.lock(0);
      planner.reset(now);
      radio::watchStart(radio::Watch::Deauth);
      break;
    case Screen::Cam:
    case Screen::CamDetail:
      camLock = s == Screen::CamDetail ? camSel.channel : 0;
      if (camLock) camCh = camLock;
      radio::watchStart(radio::Watch::Cameras);
      radio::setChannel(camCh);
      radio::camEndVisit(now, 0, 0);  // drop the unfinished measurement
      camVisitMs = now;
      break;
    case Screen::CamTest:
      radio::watchStart(radio::Watch::Device, &camSel.mac);
      radio::setChannel(camSel.channel);
      motion.start(now);
      motionSaved = false;
      break;
    case Screen::Track:
      track.seen = false;
      track.trend = 0;
      if (!trackBle) {
        planner.reset(now);
        radio::watchStart(radio::Watch::Device, &track.mac);
      }
      break;
    default: break;
  }
}

static void go(Screen s, int p) {
  leave(screen);
  prevScreen = screen;
  screen = s;
  page = p;
  enter(s);
  dirty = true;
}

static void openTrack(const char* label, const core::Mac& mac, bool ble, uint8_t ch) {
  strlcpy(track.label, label, sizeof track.label);
  track.mac = mac;
  trackBle = ble;
  planner.lock(ch);
  go(Screen::Track);
}

static void render() {
  LGFX_Sprite& c = display::canvas();
  const ui::Status st = status();
  switch (screen) {
    case Screen::Home: ui::drawHome(c, st); break;
    case Screen::Guard: ui::drawGuard(c, st, detector, planner.channel(), planner.locked()); break;
    case Screen::WifiList: ui::drawWifiList(c, st, aps, nAps, page, scanning); break;
    case Screen::WifiDetail: ui::drawWifiDetail(c, st, aps[selected], storage::isTrusted(aps[selected])); break;
    case Screen::Rogue: ui::drawRogue(c, st, findings, nFindings, page, scanning, storage::trustedCount()); break;
    case Screen::Ble: ui::drawBle(c, st, bles, page, spam.count(millis()), spam.alarm(millis())); break;
    case Screen::Cam: ui::drawCam(c, st, cams, nCams, page, camCh, camHeardMs / 1000); break;
    case Screen::CamDetail: ui::drawCamDetail(c, st, camSel); break;
    case Screen::CamTest: ui::drawCamTest(c, st, motion, millis()); break;
    case Screen::CamGuide: ui::drawCamGuide(c, st, page); break;
    case Screen::Track: ui::drawTrack(c, st, track); break;
    case Screen::System: ui::drawSystem(c, st, {storage::settings.brightness, storage::settings.battery, storage::trustedCount()}, page); break;
    case Screen::SdTest: ui::drawSdTest(c, st, sd); break;
    case Screen::Volt: ui::drawVolt(c, st, volts); break;
    case Screen::Confirm:
      if (prevScreen == Screen::SdTest)
        ui::drawConfirm(c, "Format the card?", "Everything is erased, event logs included.", "This cannot be undone.", "Erase all");
      else
        ui::drawConfirm(c, "Clear trusted networks?", "Evil Twin alerts are based on this list.", "", "Clear");
      break;
    case Screen::About: ui::drawAbout(c, st, NOBETCI_VERSION, display::panelName()); break;
  }
  display::show();
}

static void sdProgress(const ui::SdModel& m) {
  ui::drawSdTest(display::canvas(), status(), m);
  display::show();
}

static void calibrateTouch() {
  display::calibrate(storage::settings.cal);
  storage::settings.calibrated = true;
  storage::saveSettings();
  dirty = true;
}

// ---- touch ----

static void onSystemRow(int i) {
  auto& s = storage::settings;
  switch (i) {
    case 0:
      sd = ui::SdModel();
      go(Screen::SdTest);
      break;
    case 1:
      s.brightness = s.brightness <= 25 ? 100 : s.brightness - 25;
      display::setBrightness(s.brightness);
      storage::saveSettings();
      break;
    case 2:
      s.battery = !s.battery;
      batteryPct = -1;
      storage::saveSettings();
      break;
    case 3: calibrateTouch(); break;
    case 4:
      if (storage::trustedCount()) go(Screen::Confirm);
      break;
    case 5: go(Screen::About); break;
    case 6: volts = 0; go(Screen::Volt); break;
  }
}

static void onTouch(const ui::Touch& t) {
  if (t.hit == Hit::None) return;
  dirty = true;

  if (t.hit == Hit::Back) {
    switch (screen) {
      case Screen::WifiDetail: go(Screen::WifiList, selected / ui::ROWS); break;
      case Screen::Track: go(trackBle ? Screen::Ble : prevScreen == Screen::CamDetail ? Screen::CamDetail : Screen::WifiDetail); break;
      case Screen::CamDetail:
      case Screen::CamGuide: go(Screen::Cam, camPage); break;
      case Screen::CamTest: go(Screen::CamDetail); break;
      case Screen::SdTest: go(Screen::System); break;
      case Screen::Volt:
      case Screen::About: go(Screen::System, 1); break;
      default: go(Screen::Home);
    }
    return;
  }

  int count = 0;
  switch (screen) {
    case Screen::Home: {
      static const Screen target[6] = {Screen::Guard, Screen::WifiList, Screen::Rogue, Screen::Ble, Screen::Cam, Screen::System};
      if (t.hit != Hit::Tile) return;
      if (t.index == 3) { bles.clear(); spam.reset(); spamLogged = false; }
      if (t.index == 4) { radio::camClear(); nCams = camPage = 0; camHeardMs = 0; camCh = 1; }
      nAps = nFindings = 0;
      go(target[t.index]);
      if (t.index == 1 || t.index == 2) startScan();
      return;
    }
    case Screen::Guard: {
      const int ch = planner.channel();
      if (t.hit == Hit::Left) planner.lock(ch == 1 ? 13 : ch - 1);
      if (t.hit == Hit::Right) planner.lock(ch == 13 ? 1 : ch + 1);
      if (t.hit == Hit::Middle) planner.lock(planner.locked() ? 0 : ch);
      return;
    }
    case Screen::WifiList:
      count = nAps;
      if (t.hit == Hit::Middle && !scanning) startScan();
      if (t.hit == Hit::Row && !scanning && page * ui::ROWS + t.index < nAps) {
        selected = page * ui::ROWS + t.index;
        go(Screen::WifiDetail);
        return;
      }
      break;
    case Screen::WifiDetail: {
      const core::Ap& a = aps[selected];
      if (t.hit == Hit::Left) go(Screen::WifiList, selected / ui::ROWS);
      if (t.hit == Hit::Middle) {
        if (storage::isTrusted(a)) storage::removeTrusted(a);
        else storage::addTrusted(a);
      }
      if (t.hit == Hit::Right) openTrack(a.ssid[0] ? a.ssid : "(hidden network)", a.bssid, false, a.channel);
      return;
    }
    case Screen::Rogue:
      count = nFindings;
      if (t.hit == Hit::Middle && !scanning) startScan();
      break;
    case Screen::Ble:
      count = bles.size();
      if (t.hit == Hit::Row && page * ui::ROWS + t.index < count) {
        const core::BleDevice d = bles.sorted(page * ui::ROWS + t.index);
        openTrack(d.info.name[0] ? d.info.name : core::bleKindText(d.info.kind), d.addr, true, 0);
        return;
      }
      break;
    case Screen::Cam:
      count = nCams;
      camPage = page;
      if (t.hit == Hit::Middle) { go(Screen::CamGuide); return; }
      if (t.hit == Hit::Row && page * ui::ROWS + t.index < count) {
        camSel = cams[page * ui::ROWS + t.index];
        go(Screen::CamDetail);
        return;
      }
      break;
    case Screen::CamDetail:
      if (t.hit == Hit::Left) go(Screen::Cam, camPage);
      if (t.hit == Hit::Middle) go(Screen::CamTest);
      if (t.hit == Hit::Right) openTrack(ui::camTitle(camSel), camSel.mac, false, camSel.channel);
      return;
    case Screen::CamTest:
      if (t.hit == Hit::Left) go(Screen::CamDetail);
      if (t.hit == Hit::Middle && motion.done(millis())) go(Screen::CamTest);
      return;
    case Screen::CamGuide:
      count = ui::GUIDE_PAGES * ui::ROWS;
      break;
    case Screen::Track:
      if (t.hit == Hit::Left) onTouch({Hit::Back, 0});
      return;
    case Screen::System:
      count = 7;
      if (t.hit == Hit::Row && page * ui::ROWS + t.index < count) {
        onSystemRow(page * ui::ROWS + t.index);
        return;
      }
      break;
    case Screen::SdTest:
      if (t.hit == Hit::Left) go(Screen::System);
      if (t.hit == Hit::Middle) storage::sdTest(sd, sdProgress);
      if (t.hit == Hit::Right) go(Screen::Confirm);
      return;
    case Screen::Confirm: {
      const Screen from = prevScreen;
      if (t.hit != Hit::Left && t.hit != Hit::Right) return;
      if (t.hit == Hit::Right) {
        if (from == Screen::SdTest) {
          sd = ui::SdModel();
          sd.state = ui::SdState::Formatting;
          sdProgress(sd);
          if (storage::sdFormat()) storage::sdTest(sd, sdProgress);
          else sd.state = ui::SdState::Unreadable;
        } else {
          storage::clearTrusted();
        }
      }
      go(from, from == Screen::System ? 1 : 0);
      return;
    }
    case Screen::Volt:
    case Screen::About:
      if (t.hit == Hit::Left) go(Screen::System, 1);
      return;
  }
  if (t.hit == Hit::Left && page > 0) page--;
  if (t.hit == Hit::Right && page + 1 < ui::pageCount(count)) page++;
}

// Fires once per press; holding does not repeat.
static void pollTouch() {
  static bool down = false;
  static uint32_t lastMs = 0;
  int x, y;
  if (display::touch(x, y)) {
    if (!down && millis() - lastMs > 120) {
      down = true;
      onTouch(ui::hitTest(screen, x, y));
    }
    lastMs = millis();
  } else if (millis() - lastMs > 60) {
    down = false;
  }
}

// ---- measurement work ----

static void finishScan() {
  const int n = radio::scanResult(aps, sizeof aps / sizeof aps[0]);
  if (n < 0 && millis() - scanStartMs < 15000) return;
  scanning = false;
  nAps = n < 0 ? 0 : n;
  dirty = true;
  if (page >= ui::pageCount(nAps)) page = 0;
  if (screen != Screen::Rogue) return;
  nFindings = core::findRogues(aps, nAps, storage::trusted(), storage::trustedCount(), findings, sizeof findings / sizeof findings[0]);
  page = 0;
  for (int i = 0; i < nFindings; i++) {
    char mac[18], b[128];
    findings[i].ap.bssid.format(mac);
    snprintf(b, sizeof b, "%s | %s | %s | channel %d | %d dBm", core::rogueText(findings[i].kind), findings[i].ap.ssid, mac,
             findings[i].ap.channel, findings[i].ap.rssi);
    storage::logEvent("evil_twin", findings[i].severity, b);
  }
  led(nFindings && findings[0].severity == core::Severity::High, false, false);
}

static void trackSample(int rssi) {
  if (!track.seen) trackFast = trackSlow = rssi;
  track.seen = true;
  trackFast += (rssi - trackFast) * 0.25f;
  trackSlow += (rssi - trackSlow) * 0.04f;
  track.rssi = lroundf(trackFast);
  track.trend = trackFast - trackSlow > 3 ? 1 : trackFast - trackSlow < -3 ? -1 : 0;
  trackLast = millis();
}

// Refreshes the list and logs a device once each time its level rises.
static void refreshCams() {
  nCams = radio::camList(cams, sizeof cams / sizeof cams[0]);
  bool high = false;
  for (int i = 0; i < nCams; i++) {
    const core::CamDevice& d = cams[i];
    if (d.mac == camSel.mac) camSel = d;
    high |= d.level() == core::CamLevel::High;
    if (d.level() <= d.logged) continue;
    char mac[18], why[80], b[176];
    d.mac.format(mac);
    ui::camReasons(d, why, sizeof why);
    snprintf(b, sizeof b, "%s | %s | %s | channel %d | %d dBm | %d KB/s", ui::camTitle(d), mac, why, d.channel, d.rssi, d.rate);
    storage::logEvent("camera", d.level() == core::CamLevel::High ? core::Severity::High : d.level() == core::CamLevel::Mid ? core::Severity::Warn : core::Severity::Info, b);
    radio::camLogged(d.mac, d.level());
  }
  if (screen == Screen::Cam && page >= ui::pageCount(nCams)) page = 0;
  led(high, false, false);
}

static void camWork(uint32_t now) {
  if (screen == Screen::CamTest) {
    motion.add(now, radio::takeBytes());
    radio::Event e;
    while (radio::nextEvent(e)) {}
    if (motion.done(now) && !motionSaved) {
      motionSaved = true;
      const auto r = motion.result();
      // A confirmed reaction is not erased by a later inconclusive run.
      if (r == core::CamTest::Reacts || camSel.test != core::CamTest::Reacts) camSel.test = r;
      radio::camTested(camSel.mac, camSel.test);
      char mac[18], b[128];
      camSel.mac.format(mac);
      snprintf(b, sizeof b, "%s | %s | KB/s: %.0f %.0f %.0f %.0f %.0f %.0f", mac,
               r == core::CamTest::Reacts ? "reacted" : r == core::CamTest::NoData ? "too little data" : "no reaction", motion.rate(0),
               motion.rate(1), motion.rate(2), motion.rate(3), motion.rate(4), motion.rate(5));
      storage::logEvent("motion_test", r == core::CamTest::Reacts ? core::Severity::High : core::Severity::Info, b);
    }
    return;
  }
  if (now - camVisitMs < CAM_DWELL_MS) return;
  radio::camEndVisit(now, camCh, now - camVisitMs);
  camHeardMs += now - camVisitMs;
  if (!camLock) {
    camCh = camCh % 13 + 1;
    radio::setChannel(camCh);
  }
  camVisitMs = now;
}

static void work() {
  const uint32_t now = millis();
  if (scanning) finishScan();
  if (screen == Screen::Cam || screen == Screen::CamDetail || screen == Screen::CamTest) camWork(now);

  const bool watching = screen == Screen::Guard || (screen == Screen::Track && !trackBle);
  if (watching) {
    if (planner.tick(now)) radio::setChannel(planner.channel());
    radio::Event e;
    for (int i = 0; i < 64 && radio::nextEvent(e); i++) {
      if (screen == Screen::Guard) {
        detector.add(now, e.frame, e.rssi, e.channel);
        planner.onDeauth(now, e.channel);
      } else {
        trackSample(e.rssi);
      }
    }
  }
  if (screen == Screen::Guard) {
    detector.tick(now);
    if (detector.takeAlarmStart()) {
      const auto t = detector.top();
      char mac[18], b[128];
      t.bssid.format(mac);
      snprintf(b, sizeof b, "target %s | channel %d | %d dBm | %d frames in 5 s | %s", mac, t.channel, t.rssi, detector.windowCount(),
               t.broadcast ? "broadcast" : "single device");
      storage::logEvent("deauth", core::Severity::High, b);
    }
    led(detector.alarm() && (now / 250) % 2, false, false);
  }

  if (screen == Screen::Ble || (screen == Screen::Track && trackBle)) {
    radio::BleEvent e;
    for (int i = 0; i < 48 && radio::nextBle(e); i++) {
      if (screen == Screen::Track) {
        if (e.addr == track.mac) trackSample(e.rssi);
        continue;
      }
      spam.add(now, e.addr, e.info.kind);
      if (bles.upsert(now, e.addr, e.info, e.rssi) && core::isTracker(e.info.kind)) {
        char mac[18], b[96];
        e.addr.format(mac);
        snprintf(b, sizeof b, "%s | %s | %d dBm", core::bleKindText(e.info.kind), mac, e.rssi);
        storage::logEvent("tracker", core::Severity::Info, b);
      }
    }
    if (screen == Screen::Ble) {
      const bool a = spam.alarm(now);
      if (a && !spamLogged) {
        char b[48];
        snprintf(b, sizeof b, "%d different addresses in 10 s", spam.count(now));
        storage::logEvent("ble_spam", core::Severity::High, b);
      }
      spamLogged = a;
      led(a && (now / 250) % 2, false, false);
    }
  }
  if (screen == Screen::Track) track.ageMs = track.seen ? now - trackLast : 0;
}

// Voltage before the 100K/100K divider, in millivolts.
static int readDivider(int samples) {
  uint32_t sum = 0;
  for (int i = 0; i < samples; i++) sum += analogReadMilliVolts(board::BAT_ADC);
  return sum * 2 / samples;
}

static void measureBattery() {
  if (!storage::settings.battery) return;
  const int pct = core::batteryPercent(readDivider(16));
  batteryPct = batteryPct < 0 ? pct : (batteryPct * 3 + pct) / 4;
}

void setup() {
  Serial.begin(115200);
  pinMode(board::LED_R, OUTPUT);
  pinMode(board::LED_G, OUTPUT);
  pinMode(board::LED_B, OUTPUT);
  led(false, false, false);
  pinMode(board::BTN_BOOT, INPUT_PULLUP);

  if (!display::begin()) {
    Serial.println("Not enough memory for the display canvas");
    for (;;) { led(true, false, false); delay(200); led(false, false, false); delay(200); }
  }
  storage::begin();
  display::setBrightness(storage::settings.brightness);
  Serial.printf("Nobetci %s, display %s, SD %s, free heap %u\n", NOBETCI_VERSION, display::panelName(),
                storage::sdReady() ? "present" : "absent", unsigned(ESP.getFreeHeap()));
  if (storage::settings.calibrated) display::applyCalibration(storage::settings.cal);
  else calibrateTouch();  // first boot: asks for the corners
}

void loop() {
  pollTouch();
  work();

  // If touch has drifted the menu may be unreachable: hold BOOT for 3 s to recalibrate.
  static uint32_t bootMs = 0;
  if (digitalRead(board::BTN_BOOT)) bootMs = 0;
  else if (!bootMs) bootMs = millis() | 1;
  else if (millis() - bootMs > 3000) { calibrateTouch(); bootMs = 0; }

  static uint32_t second = 0, frame = 0;
  if (millis() - second >= 1000) {
    second = millis();
    measureBattery();
    if (screen == Screen::Ble) {
      bles.expire(millis());
      bles.sort();
      if (page >= ui::pageCount(bles.size())) page = 0;
    }
    if (screen == Screen::Cam || screen == Screen::CamDetail) refreshCams();
    dirty = true;
  }
  const bool live = screen == Screen::Guard || screen == Screen::Track || screen == Screen::Cam || screen == Screen::CamTest || screen == Screen::Volt;
  if (dirty || (live && millis() - frame >= 200)) {
    frame = millis();
    dirty = false;
    if (screen == Screen::Volt) volts = readDivider(64);
    render();
  }
  delay(5);
}
