#include "screens.h"

#include <stdio.h>
#include <string.h>

#include "fonts.h"

namespace ui {

using core::Severity;

// Palette indices
enum : uint8_t { BG, SURFACE, LINE, TEXT, MUTED, AMBER, GREEN, RED, AMBER_BG, GREEN_BG, RED_BG, PALETTE_SIZE };
static const uint32_t PALETTE[PALETTE_SIZE] = {0x0D1420, 0x1B2636, 0x34445C, 0xF1F4F8, 0xA3B1C6, 0xFFB938,
                                               0x4FD08F, 0xFF5B55, 0x46340C, 0x123A2A, 0x541A1F};

static const int HEAD = 32, ROW_H = 41, LIST_Y = 34, FOOT_Y = 200;

bool prepareCanvas(LGFX_Sprite& c) {
  c.setColorDepth(4);
  if (!c.createSprite(W, H)) return false;
  c.createPalette();
  for (int i = 0; i < PALETTE_SIZE; i++) c.setPaletteColor(i, PALETTE[i]);
  c.setTextWrap(false);
  return true;
}

int pageCount(int n) { return n <= 0 ? 1 : (n + ROWS - 1) / ROWS; }

// ---- helpers ----

static void text(LGFX_Sprite& c, const lgfx::IFont* f, const char* s, int x, int y, uint8_t color,
                 textdatum_t d = textdatum_t::middle_left) {
  c.setFont(f);
  c.setTextDatum(d);
  c.setTextColor(color);
  c.drawString(s, x, y);
}

// Appends an ellipsis when too wide; never splits a multi-byte character.
static void fitText(LGFX_Sprite& c, const lgfx::IFont* f, const char* s, int x, int y, int maxW, uint8_t color) {
  c.setFont(f);
  char b[96];
  snprintf(b, sizeof b - 4, "%s", s);
  if (c.textWidth(b) > maxW) {
    size_t n = strlen(b);
    while (n > 0) {
      do n--; while (n > 0 && (b[n] & 0xC0) == 0x80);
      strcpy(b + n, "\u2026");
      if (c.textWidth(b) <= maxW) break;
      b[n] = 0;
    }
  }
  text(c, f, b, x, y, color);
}

static void header(LGFX_Sprite& c, const char* title, const Status& st, bool back = true) {
  c.fillScreen(BG);
  if (back) {
    c.fillTriangle(10, 16, 18, 8, 18, 24, AMBER);
    text(c, &fontTitle, title, 30, 16, TEXT);
  } else {
    c.fillCircle(17, 16, 5, AMBER);
    c.drawCircle(17, 16, 9, AMBER);
    text(c, &fontTitle, title, 34, 16, TEXT);
  }
  int x = W - 10;
  if (st.battery >= 0) {
    char b[16];
    snprintf(b, sizeof b, "%d%%", st.battery);
    text(c, &fontSmall, b, x, 16, st.battery <= 15 ? RED : MUTED, textdatum_t::middle_right);
    x -= 34;
  }
  if (st.sd) text(c, &fontSmall, "SD", x, 16, MUTED, textdatum_t::middle_right);
  c.drawFastHLine(0, HEAD - 1, W, LINE);
}

static void button(LGFX_Sprite& c, int slot, const char* label, bool enabled = true, bool primary = false) {
  // Three equal bottom buttons
  const int w = 100, x = 6 + slot * 104;
  const uint8_t bg = primary ? AMBER : SURFACE;
  if (!enabled) {
    c.drawRoundRect(x, FOOT_Y, w, 34, 5, LINE);
    text(c, &fontBody, label, x + w / 2, FOOT_Y + 17, LINE, textdatum_t::middle_center);
    return;
  }
  c.fillRoundRect(x, FOOT_Y, w, 34, 5, bg);
  text(c, &fontBody, label, x + w / 2, FOOT_Y + 17, primary ? BG : TEXT, textdatum_t::middle_center);
}

static void pager(LGFX_Sprite& c, int page, int n, const char* mid, bool primary = false, bool midEnabled = true) {
  button(c, 0, "Previous", page > 0);
  button(c, 1, mid, midEnabled, primary);
  button(c, 2, "Next", page + 1 < pageCount(n));
}

static void emptyState(LGFX_Sprite& c, const char* title, const char* l1, const char* l2 = "") {
  text(c, &fontTitle, title, W / 2, 92, TEXT, textdatum_t::middle_center);
  text(c, &fontSmall, l1, W / 2, 118, MUTED, textdatum_t::middle_center);
  text(c, &fontSmall, l2, W / 2, 134, MUTED, textdatum_t::middle_center);
}

static uint8_t signalColor(int rssi) { return rssi >= -60 ? GREEN : rssi >= -78 ? AMBER : MUTED; }

static void bars(LGFX_Sprite& c, int x, int cy, int rssi) {
  const int lit = rssi >= -55 ? 4 : rssi >= -67 ? 3 : rssi >= -78 ? 2 : 1;
  for (int i = 0; i < 4; i++) {
    const int h = 4 + i * 4;
    c.fillRect(x + i * 6, cy + 8 - h, 4, h, i < lit ? signalColor(rssi) : LINE);
  }
}

static void row(LGFX_Sprite& c, int i, const char* title, const char* sub, int rssi, uint8_t mark = 0) {
  const int y = LIST_Y + i * ROW_H;
  if (mark) c.fillRect(0, y + 4, 4, ROW_H - 9, mark);
  fitText(c, &fontBody, title, 12, y + 12, 234, TEXT);
  fitText(c, &fontSmall, sub, 12, y + 29, 234, mark == RED ? RED : MUTED);
  if (rssi) {
    bars(c, 288, y + 12, rssi);
    char b[16];
    snprintf(b, sizeof b, "%d", rssi);
    text(c, &fontSmall, b, 310, y + 30, MUTED, textdatum_t::middle_right);
  }
  c.drawFastHLine(12, y + ROW_H - 1, W - 24, SURFACE);
}

// ---- touch ----

Touch hitTest(Screen s, int x, int y) {
  if (x < 0 || y < 0 || x >= W || y >= H) return {};
  if (s == Screen::Home) {
    if (y < HEAD) return {};
    const int cx = x * 3 / W, cy = (y - HEAD) * 2 / (H - HEAD);
    return {Hit::Tile, cy * 3 + cx};
  }
  if (s != Screen::Confirm && y < HEAD + 4 && x < 130) return {Hit::Back, 0};
  if (y >= FOOT_Y - 4) return {x < 108 ? Hit::Left : x < 212 ? Hit::Middle : Hit::Right, 0};
  const bool list = s == Screen::WifiList || s == Screen::Rogue || s == Screen::Ble || s == Screen::Cam || s == Screen::System;
  if (list && y >= LIST_Y) {
    const int i = (y - LIST_Y) / ROW_H;
    if (i < ROWS) return {Hit::Row, i};
  }
  return {};
}

// ---- icons (basic shapes only) ----

static void icon(LGFX_Sprite& c, int k, int x, int y) {
  switch (k) {
    case 0:  // shield
      c.fillRoundRect(x - 13, y - 14, 26, 17, 3, AMBER);
      c.fillTriangle(x - 13, y + 1, x + 12, y + 1, x, y + 15, AMBER);
      c.fillRect(x - 2, y - 9, 4, 11, BG);
      c.fillRect(x - 2, y + 5, 4, 4, BG);
      break;
    case 1:  // radiating signal
      for (int r = 8; r <= 22; r += 7) c.fillArc(x, y + 11, r, r + 3, 225, 315, AMBER);
      c.fillCircle(x, y + 10, 3, AMBER);
      break;
    case 2:  // two twin networks
      c.fillCircle(x - 7, y, 9, AMBER);
      c.drawCircle(x + 7, y, 9, AMBER);
      c.drawCircle(x + 7, y, 8, AMBER);
      break;
    case 3:  // bluetooth
      for (int i = 0; i < 3; i++) {
        c.drawLine(x + i, y - 15, x + i, y + 15, AMBER);
        c.drawLine(x + i, y - 15, x + 8 + i, y - 7, AMBER);
        c.drawLine(x + 8 + i, y - 7, x - 8 + i, y + 7, AMBER);
        c.drawLine(x + i, y + 15, x + 8 + i, y + 7, AMBER);
        c.drawLine(x + 8 + i, y + 7, x - 8 + i, y - 7, AMBER);
      }
      break;
    case 4:  // camera
      c.fillRoundRect(x - 16, y - 9, 32, 22, 3, AMBER);
      c.fillRect(x - 6, y - 13, 12, 5, AMBER);
      c.fillCircle(x, y + 2, 7, BG);
      c.fillCircle(x, y + 2, 3, AMBER);
      break;
    default:  // sliders
      for (int i = 0; i < 3; i++) {
        const int yy = y - 10 + i * 10;
        c.fillRect(x - 15, yy - 1, 30, 3, AMBER);
        c.fillCircle(x + (i == 1 ? 7 : -6), yy, 5, AMBER);
        c.fillCircle(x + (i == 1 ? 7 : -6), yy, 2, BG);
      }
  }
}

// ---- screens ----

void drawHome(LGFX_Sprite& c, const Status& st) {
  header(c, "Nöbetçi", st, false);
  static const char* const names[6] = {"Attack Watch", "Networks", "Evil Twin", "Bluetooth", "Find Camera", "System"};
  for (int i = 0; i < 6; i++) {
    const int x = 6 + (i % 3) * 104, y = 38 + (i / 3) * 101;
    c.fillRoundRect(x, y, 100, 96, 6, SURFACE);
    icon(c, i, x + 50, y + 38);
    text(c, &fontBody, names[i], x + 50, y + 78, TEXT, textdatum_t::middle_center);
  }
}

void drawGuard(LGFX_Sprite& c, const Status& st, const core::DeauthDetector& d, uint8_t ch, bool locked) {
  header(c, "Attack Watch", st);
  const bool alarm = d.alarm();
  const int n = d.windowCount();
  const auto top = d.top();
  char b[64], mac[18];

  c.fillRect(0, HEAD, W, 70, alarm ? RED_BG : n ? AMBER_BG : GREEN_BG);
  const uint8_t tone = alarm ? RED : n ? AMBER : GREEN;
  snprintf(b, sizeof b, "%d", n > 9999 ? 9999 : n);
  text(c, &fontBig, b, 12, HEAD + 34, tone);
  const int tx = 28 + c.textWidth(b);
  text(c, &fontTitle, alarm ? "Deauth attack!" : n ? "A few disconnects" : "All quiet", tx, HEAD + 25, TEXT);
  text(c, &fontSmall, "deauth frames in the last 5 s", tx, HEAD + 47, MUTED);

  // Chart of the last 60 seconds
  const int gx = 10, gy = 112, gh = 38;
  int peak = core::DeauthDetector::THRESHOLD;
  for (int i = 0; i < 60; i++)
    if (d.history(i) > peak) peak = d.history(i);
  for (int i = 0; i < 60; i++) {
    const int v = d.history(59 - i);
    const int h = v ? 2 + v * (gh - 2) / peak : 1;
    c.fillRect(gx + i * 5, gy + gh - h, 4, h, v ? tone : LINE);
  }
  text(c, &fontSmall, "60 s ago", gx, gy + gh + 8, MUTED);
  text(c, &fontSmall, "now", W - 10, gy + gh + 8, MUTED, textdatum_t::middle_right);

  if (top.count) {
    top.bssid.format(mac);
    snprintf(b, sizeof b, "Target %s  channel %d", mac, top.channel);
    fitText(c, &fontSmall, b, 10, 175, 300, TEXT);
    snprintf(b, sizeof b, "%s  ·  signal %d  ·  reason: %s", top.broadcast ? "Broadcast" : "One device", top.rssi, core::reasonText(top.reason));
    fitText(c, &fontSmall, b, 10, 189, 300, MUTED);
  } else {
    snprintf(b, sizeof b, locked ? "Listening on channel %d" : "Hopping all channels, now on %d", ch);
    text(c, &fontSmall, b, 10, 182, MUTED);
  }
  button(c, 0, "Channel -");
  snprintf(b, sizeof b, locked ? "Channel %d" : "Auto", ch);
  button(c, 1, b, true, !locked);
  button(c, 2, "Channel +");
}

void drawWifiList(LGFX_Sprite& c, const Status& st, const core::Ap* aps, int n, int page, bool scanning) {
  char b[64];
  snprintf(b, sizeof b, n ? "Networks (%d)" : "Networks", n);
  header(c, b, st);
  if (!n) {
    if (scanning) emptyState(c, "Listening\u2026", "Takes about 3 seconds.");
    else emptyState(c, "No networks found", "This device only hears 2.4 GHz networks.", "Try scanning again.");
  }
  for (int i = 0; i < ROWS && page * ROWS + i < n; i++) {
    const core::Ap& a = aps[page * ROWS + i];
    snprintf(b, sizeof b, "%s  ·  channel %d", core::securityText(a.sec), a.channel);
    row(c, i, a.ssid[0] ? a.ssid : "(hidden network)", b, a.rssi, a.sec <= core::Security::Wep ? AMBER : 0);
  }
  pager(c, page, n, scanning ? "Scanning" : "Refresh", !scanning, !scanning);
}

static void field(LGFX_Sprite& c, int y, const char* k, const char* v, uint8_t color = TEXT) {
  text(c, &fontSmall, k, 12, y, MUTED);
  fitText(c, &fontBody, v, 100, y, 210, color);
}

void drawWifiDetail(LGFX_Sprite& c, const Status& st, const core::Ap& a, bool trusted) {
  header(c, "Network Details", st);
  char b[32];
  fitText(c, &fontTitle, a.ssid[0] ? a.ssid : "(hidden network)", 12, 52, 296, TEXT);
  a.bssid.format(b);
  field(c, 80, "Address", b);
  field(c, 102, "Security", core::securityText(a.sec), a.sec <= core::Security::Wep ? AMBER : TEXT);
  snprintf(b, sizeof b, "%d", a.channel);
  field(c, 124, "Channel", b);
  snprintf(b, sizeof b, "%d dBm", a.rssi);
  field(c, 146, "Signal", b, signalColor(a.rssi));
  field(c, 168, "Status", trusted ? "Trusted network" : "Not saved", trusted ? GREEN : TEXT);
  button(c, 0, "Back to list");
  button(c, 1, trusted ? "Untrust" : "Trust", a.ssid[0] != 0, !trusted);
  button(c, 2, "Locate");
}

static uint8_t severityColor(Severity s) { return s == Severity::High ? RED : s == Severity::Warn ? AMBER : MUTED; }

void drawRogue(LGFX_Sprite& c, const Status& st, const core::Finding* f, int n, int page, bool scanning, int nTrusted) {
  char b[80];
  header(c, "Evil Twin", st);
  if (!n) {
    if (scanning) emptyState(c, "Listening\u2026", "Takes about 3 seconds.");
    else if (!nTrusted) emptyState(c, "Nothing suspicious", "To protect your own network, open Networks,", "select it and tap \"Trust\".");
    else {
      snprintf(b, sizeof b, "Compared with %d trusted entries.", nTrusted);
      emptyState(c, "Nothing suspicious", b);
    }
  }
  for (int i = 0; i < ROWS && page * ROWS + i < n; i++) {
    const core::Finding& x = f[page * ROWS + i];
    snprintf(b, sizeof b, "%s: %s", core::severityText(x.severity), core::rogueText(x.kind));
    row(c, i, x.ap.ssid, b, x.ap.rssi, severityColor(x.severity));
  }
  pager(c, page, n, scanning ? "Scanning" : "Refresh", !scanning, !scanning);
}

void drawBle(LGFX_Sprite& c, const Status& st, const core::BleTable& t, int page, int spamCount, bool spam) {
  char b[64], mac[18];
  snprintf(b, sizeof b, t.size() ? "Bluetooth (%d)" : "Bluetooth", t.size());
  header(c, b, st);
  if (!t.size()) emptyState(c, "Listening\u2026", "Nearby devices will appear here.");
  for (int i = 0; i < ROWS && page * ROWS + i < t.size(); i++) {
    const core::BleDevice& d = t.sorted(page * ROWS + i);
    const bool tr = core::isTracker(d.info.kind);
    d.addr.format(mac);
    const int m = (d.lastMs - d.firstMs) / 60000, s = (d.lastMs - d.firstMs) / 1000 % 60;
    if (d.info.name[0] && !tr) snprintf(b, sizeof b, "%s  ·  %d:%02d", core::bleKindText(d.info.kind), m, s);
    else snprintf(b, sizeof b, "%s  ·  %d:%02d", mac, m, s);
    row(c, i, d.info.name[0] && !tr ? d.info.name : core::bleKindText(d.info.kind), b, d.rssi, tr ? AMBER : 0);
  }
  if (spam) {
    c.fillRect(0, 0, W, HEAD, RED_BG);
    c.fillTriangle(10, 16, 18, 8, 18, 24, AMBER);
    snprintf(b, sizeof b, "Popup spam: %d addresses", spamCount);
    text(c, &fontTitle, b, 30, 16, TEXT);
  }
  snprintf(b, sizeof b, "%d/%d", page + 1, pageCount(t.size()));
  pager(c, page, t.size(), b, false, false);
}

const char* camTitle(const core::CamDevice& d) {
  if (d.ssid[0]) return d.ssid;
  if (d.oui.cls != core::OuiClass::None) return d.oui.vendor;
  return d.mac.isLocal() ? "Device hiding its address" : "Unknown-brand device";
}

void camReasons(const core::CamDevice& d, char* out, int size) {
  int w = 0;
  out[0] = 0;
  auto add = [&](const char* s) {
    if (w < size) w += snprintf(out + w, size - w, "%s%s", w ? "  ·  " : "", s);
  };
  if (d.test == core::CamTest::Reacts) add("reacts to motion");
  if (d.streaming()) add("constant upload");
  if (d.ssid[0]) add("camera network name");
  if (d.oui.cls == core::OuiClass::Camera) add("camera brand");
  if (d.oui.cls == core::OuiClass::Module) add("smart-device module");
  if (d.mac.isLocal() && !d.ssid[0]) add("may be a phone");
}

static uint8_t camColor(core::CamLevel l) { return l == core::CamLevel::High ? RED : l == core::CamLevel::Mid ? AMBER : 0; }

void drawCam(LGFX_Sprite& c, const Status& st, const core::CamDevice* d, int n, int page, uint8_t ch, int sec) {
  char b[96];
  snprintf(b, sizeof b, n ? "Find Camera (%d)" : "Find Camera", n);
  header(c, b, st);
  snprintf(b, sizeof b, "%d:%02d", sec / 60, sec % 60);
  text(c, &fontSmall, b, 236, 16, sec < 180 ? AMBER : GREEN, textdatum_t::middle_right);
  if (!n) {
    snprintf(b, sizeof b, "Listening on channel %d. Wait at least 3 minutes.", ch);
    emptyState(c, "Nothing found yet", b, "An empty list does not prove the room is clean.");
  }
  for (int i = 0; i < ROWS && page * ROWS + i < n; i++) {
    const core::CamDevice& x = d[page * ROWS + i];
    camReasons(x, b, sizeof b);
    row(c, i, camTitle(x), b, x.rssi, camColor(x.level()));
  }
  pager(c, page, n, "Guide");
}

void drawCamDetail(LGFX_Sprite& c, const Status& st, const core::CamDevice& d) {
  using core::CamLevel;
  header(c, "Suspicious Device", st);
  const CamLevel l = d.level();
  c.fillRect(0, HEAD, W, 42, l == CamLevel::High ? RED_BG : l == CamLevel::Mid ? AMBER_BG : SURFACE);
  text(c, &fontTitle, l == CamLevel::High ? "Likely a camera" : l == CamLevel::Mid ? "Possibly a camera" : "Weak sign", 12, HEAD + 14,
       l == CamLevel::High ? RED : l == CamLevel::Mid ? AMBER : TEXT);
  char b[96];
  camReasons(d, b, sizeof b);
  fitText(c, &fontSmall, b[0] ? b : "no clear sign right now", 12, HEAD + 32, 296, TEXT);
  field(c, 90, "Device", camTitle(d));
  d.mac.format(b);
  field(c, 111, "Address", b);
  snprintf(b, sizeof b, d.streaming() ? "%d KB/s, constant" : "%d KB/s", d.rate);
  field(c, 132, "Upload", b, d.streaming() ? AMBER : TEXT);
  snprintf(b, sizeof b, "%d dBm, %s", d.rssi, d.rssi >= -55 ? "very close" : d.rssi >= -67 ? "may be in this room" : "may be far away");
  field(c, 153, "Signal", b, signalColor(d.rssi));
  using core::CamTest;
  field(c, 174, "Motion", d.test == CamTest::Reacts ? "Reacted" : d.test == CamTest::NoReaction ? "No reaction seen"
        : d.test == CamTest::NoData ? "Not enough data" : "Not tested", d.test == CamTest::Reacts ? RED : TEXT);
  button(c, 0, "Back to list");
  button(c, 1, "Motion test", true, true);
  button(c, 2, "Locate");
}

void drawCamTest(LGFX_Sprite& c, const Status& st, const core::MotionTest& t, uint32_t now) {
  using core::MotionTest;
  header(c, "Motion Test", st);
  const int p = t.phase(now);
  char b[48];
  if (p < MotionTest::PHASES) {
    const bool move = p >= 0 && MotionTest::moving(p);
    c.fillRect(0, HEAD, W, 92, p < 0 ? SURFACE : move ? AMBER_BG : GREEN_BG);
    text(c, &fontTitle, p < 0 ? "Get ready" : move ? "MOVE" : "STAY STILL", W / 2, HEAD + 22, p < 0 ? TEXT : move ? AMBER : GREEN, textdatum_t::middle_center);
    text(c, &fontSmall, p < 0 ? "Put the device down, stand mid-room." : move ? "Wave your arms, switch the light on and off." : "Leave the light alone too.", W / 2, HEAD + 42, TEXT,
         textdatum_t::middle_center);
    snprintf(b, sizeof b, "%d", int(t.remainingMs(now) / 1000) + 1);
    text(c, &fontBig, b, W / 2, HEAD + 70, TEXT, textdatum_t::middle_center);
  } else {
    const auto r = t.result();
    const bool hit = r == core::CamTest::Reacts;
    c.fillRect(0, HEAD, W, 92, hit ? RED_BG : SURFACE);
    text(c, &fontTitle, hit ? "Reacts to motion" : r == core::CamTest::NoData ? "Not enough data" : "No reaction seen", W / 2, HEAD + 26, hit ? RED : TEXT, textdatum_t::middle_center);
    text(c, &fontSmall, hit ? "Strong sign. Run it once more to be sure," : r == core::CamTest::NoData ? "Too little traffic, or the signal is weak." : "This does not rule out a camera: it may face", W / 2,
         HEAD + 52, TEXT, textdatum_t::middle_center);
    text(c, &fontSmall, hit ? "then use \"Locate\" to find it." : r == core::CamTest::NoData ? "Move closer and try again." : "another way or stream at a constant rate.", W / 2, HEAD + 68, TEXT,
         textdatum_t::middle_center);
  }
  // Rate per phase: green = still, amber = moving
  float peak = 1;
  for (int i = 0; i < MotionTest::PHASES; i++)
    if (t.rate(i) > peak) peak = t.rate(i);
  for (int i = 0; i < MotionTest::PHASES; i++) {
    const int x = 16 + i * 49, h = 2 + int(t.rate(i) * 44 / peak);
    c.fillRect(x, 180 - h, 40, h, i > p ? LINE : MotionTest::moving(i) ? AMBER : GREEN);
  }
  text(c, &fontSmall, "green: still   amber: moving   (upload rate)", 12, 190, MUTED);
  const bool end = p >= MotionTest::PHASES;
  button(c, 0, end ? "Back" : "Cancel");
  if (end) button(c, 1, "Repeat", true, true);
}

void drawCamGuide(LGFX_Sprite& c, const Status& st, int page) {
  static const char* const g[GUIDE_PAGES][6] = {
      {"1. Scan with this device", "Turn off Wi-Fi on your own devices.", "Wait mid-room for at least 3 minutes.", "Tap red and amber rows, run the", "\"Motion test\", then use \"Locate\".", ""},
      {"2. Check suspicious spots", "Inspect anything facing the bed or shower:", "smoke detector, clock, socket, charger,", "mirror, air vent, TV box, lamp.", "Look for pinhole-sized openings.", ""},
      {"3. Search with light", "Lights off, hold a torch at eye level.", "A lens reflects as a small bright dot.", "In the dark, scan with your phone's front", "camera: a purple or white glow may be IR.", ""},
      {"4. If you find one", "Do not touch, dismantle or unplug it.", "Take photos and video, leave the room.", "Call the police and get a written report.", "Wired, SD-card and 5 GHz cameras are not", "heard here: never skip steps 2 and 3."}};
  header(c, "Room Check", st);
  text(c, &fontTitle, g[page][0], 12, 56, AMBER);
  for (int i = 1; i < 6; i++) fitText(c, &fontBody, g[page][i], 12, 62 + i * 23, 300, TEXT);
  char b[16];
  snprintf(b, sizeof b, "%d/%d", page + 1, GUIDE_PAGES);
  pager(c, page, GUIDE_PAGES * ROWS, b, false, false);
}

void drawTrack(LGFX_Sprite& c, const Status& st, const TrackModel& m) {
  header(c, "Locate", st);
  char b[32];
  fitText(c, &fontTitle, m.label, 12, 48, 296, TEXT);
  m.mac.format(b);
  text(c, &fontSmall, b, 12, 66, MUTED);
  const bool live = m.seen && m.ageMs < 5000;
  if (!m.seen) {
    emptyState(c, "Waiting for signal\u2026", "This can take a while if the device is quiet.");
  } else {
    const uint8_t col = live ? signalColor(m.rssi) : LINE;
    snprintf(b, sizeof b, "%d", m.rssi);
    text(c, &fontBig, b, 12, 104, live ? col : MUTED);
    const int tx = 24 + c.textWidth(b);
    const char* near = m.rssi >= -45 ? "Very close" : m.rssi >= -60 ? "Close" : m.rssi >= -75 ? "Medium range" : "Far";
    text(c, &fontTitle, live ? near : "Signal lost", tx, 95, TEXT);
    text(c, &fontSmall, !live ? "Showing the last value" : m.trend > 0 ? "Getting closer" : m.trend < 0 ? "Moving away" : "Move around slowly", tx, 114, MUTED);
    // Fill for -100..-30 dBm
    int f = (m.rssi + 100) * 296 / 70;
    f = f < 6 ? 6 : f > 296 ? 296 : f;
    c.fillRoundRect(12, 138, 296, 26, 5, SURFACE);
    c.fillRoundRect(12, 138, f, 26, 5, col);
  }
  text(c, &fontSmall, "Walls and bodies affect signal, try several angles.", 12, 182, MUTED);
  button(c, 0, "Done");
}

void drawSystem(LGFX_Sprite& c, const Status& st, const SystemModel& m, int page) {
  header(c, "System", st);
  char bright[48], trust[40];
  snprintf(bright, sizeof bright, "%d%%, tap to change", m.brightness);
  snprintf(trust, sizeof trust, "%d saved", m.trusted);
  const char* const t[7] = {"SD Card Test", "Brightness", "Battery Gauge", "Touch Calibration", "Clear Trusted Networks", "About", "Voltmeter"};
  const char* const s[7] = {"Write, read and format", bright,
                            m.batteryOn ? "On" : "Off (enable once the resistors are fitted)",
                            "Recalibrate if touches are off", trust, "Version and licence", "For setting the MT3608 output to 5 V"};
  for (int i = 0; i < ROWS && page * ROWS + i < 7; i++) row(c, i, t[page * ROWS + i], s[page * ROWS + i], 0);
  char b[16];
  snprintf(b, sizeof b, "%d/2", page + 1);
  pager(c, page, 7, b, false, false);
}

void drawSdTest(LGFX_Sprite& c, const Status& st, const SdModel& m) {
  header(c, "SD Card Test", st);
  char b[64];
  switch (m.state) {
    case SdState::Idle: emptyState(c, "Insert a card and start", "Writes a 1 MB test file and reads it back.", "Files already on the card are not touched."); break;
    case SdState::NoCard: emptyState(c, "Card not readable", "Missing, faulty or in an unknown format.", "Reinsert it or format it."); break;
    case SdState::Unreadable: emptyState(c, "Format failed", "If a card is inserted, it is probably faulty."); break;
    case SdState::Full: emptyState(c, "Card is full", "The test needs at least 2 MB of free space."); break;
    case SdState::Formatting: emptyState(c, "Formatting\u2026", "Do not remove the card or the USB cable."); break;
    case SdState::Running:
      text(c, &fontTitle, "Testing\u2026", W / 2, 92, TEXT, textdatum_t::middle_center);
      c.fillRoundRect(40, 116, 240, 18, 5, SURFACE);
      c.fillRoundRect(40, 116, 10 + m.progress * 230 / 100, 18, 5, AMBER);
      break;
    case SdState::Good:
    case SdState::Bad: {
      const bool ok = m.state == SdState::Good;
      c.fillRect(0, HEAD, W, 50, ok ? GREEN_BG : RED_BG);
      text(c, &fontTitle, ok ? "Card is healthy" : "Card is faulty", 12, HEAD + 17, ok ? GREEN : RED);
      text(c, &fontSmall, ok ? "Data was read back exactly as written." : "Data did not read back, do not use this card.", 12, HEAD + 36, TEXT);
      snprintf(b, sizeof b, "%u MB, %u MB free", unsigned(m.sizeMb), unsigned(m.freeMb));
      field(c, 104, "Capacity", b);
      snprintf(b, sizeof b, "%d KB/s", m.writeKBs);
      field(c, 128, "Write", b);
      snprintf(b, sizeof b, "%d KB/s", m.readKBs);
      field(c, 152, "Read", b);
      break;
    }
  }
  if (m.state == SdState::Running || m.state == SdState::Formatting) return;
  button(c, 0, "Back");
  button(c, 1, "Start", true, true);
  button(c, 2, "Format");
}

void drawVolt(LGFX_Sprite& c, const Status& st, int mv) {
  header(c, "Voltmeter", st);
  char b[16];
  const bool none = mv < 500, over = mv > 6000;  // above 6 V the ADC saturates behind the divider, the number is unreliable
  const bool good = mv >= 4900 && mv <= 5200;
  if (none || over) strcpy(b, "-.--");
  else snprintf(b, sizeof b, "%d.%02d", (mv + 5) / 1000, (mv + 5) % 1000 / 10);
  const uint8_t col = good ? GREEN : over ? RED : none ? MUTED : AMBER;
  text(c, &fontBig, b, 24, 78, col);
  text(c, &fontTitle, "V", 34 + c.textWidth(b), 88, col);
  text(c, &fontTitle, good ? "OK, 5 V is set" : over ? "Too high: unplug it" : none ? "No voltage" : mv < 4900 ? "Below 5 V" : "Above 5 V", 24, 122, TEXT);
  text(c, &fontSmall, over ? "Not suitable for more than 6 V." : none ? "Check the wires and resistors." : good ? "Leave the screw alone now." : "Turn the screw a little and watch the number.", 24, 142, MUTED);
  // 4.0 - 6.0 V scale
  c.fillRoundRect(24, 162, 272, 12, 5, SURFACE);
  c.fillRect(24 + (4900 - 4000) * 272 / 2000, 162, (5200 - 4900) * 272 / 2000, 12, GREEN_BG);
  if (!none) {
    const int x = 24 + (mv < 4000 ? 0 : mv > 6000 ? 2000 : mv - 4000) * 268 / 2000;
    c.fillRect(x, 157, 4, 22, col);
  }
  text(c, &fontSmall, "4 V", 24, 188, MUTED);
  text(c, &fontSmall, "5 V", 160, 188, MUTED, textdatum_t::middle_center);
  text(c, &fontSmall, "6 V", 296, 188, MUTED, textdatum_t::middle_right);
  button(c, 0, "Back");
}

void drawConfirm(LGFX_Sprite& c, const char* title, const char* l1, const char* l2, const char* yes) {
  c.fillScreen(BG);
  text(c, &fontTitle, title, W / 2, 76, TEXT, textdatum_t::middle_center);
  text(c, &fontSmall, l1, W / 2, 106, MUTED, textdatum_t::middle_center);
  text(c, &fontSmall, l2, W / 2, 122, MUTED, textdatum_t::middle_center);
  button(c, 0, "Cancel");
  c.fillRoundRect(214, FOOT_Y, 100, 34, 5, RED);
  text(c, &fontBody, yes, 264, FOOT_Y + 17, BG, textdatum_t::middle_center);
}

void drawAbout(LGFX_Sprite& c, const Status& st, const char* version, const char* panel) {
  header(c, "About", st);
  field(c, 54, "Version", version);
  field(c, 76, "Display", panel);
  field(c, 98, "Licence", "MIT");
  field(c, 120, "Source", "github.com/D3NIZ-D");
  text(c, &fontSmall, "Listens only: it never sends attack frames", 12, 152, MUTED);
  text(c, &fontSmall, "and never joins a network.", 12, 167, MUTED);
  button(c, 0, "Back");
}

}  // namespace ui
