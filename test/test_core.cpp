// Detection logic tests. Run: ./test/run.sh
#include <cstdio>
#include <cstring>
#include <string>

#include "ble.h"
#include "camera.h"
#include "deauth.h"
#include "oui.h"
#include "rogue.h"
#include "text.h"
using namespace core;

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d  %s\n", __FILE__, __LINE__, #c); } } while (0)

static Mac mac(uint8_t last, uint8_t first = 0x10) { return Mac{{first, 2, 3, 4, 5, last}}; }

static Frame deauth(uint8_t bss = 1, bool bcast = true) {
  Frame f{};
  f.type = FrameType::Mgmt;
  f.subtype = SUB_DEAUTH;
  f.dst = bcast ? Mac{{255, 255, 255, 255, 255, 255}} : mac(9);
  f.src = f.bssid = mac(bss);
  f.reason = 7;
  return f;
}

static void testFrames() {
  uint8_t p[30] = {0xC0, 0x00, 0, 0, 255, 255, 255, 255, 255, 255, 1, 2, 3, 4, 5, 6, 1, 2, 3, 4, 5, 6, 0, 0, 7, 0};
  Frame f;
  CHECK(parseFrame(p, 26, f) && f.isDeauth() && f.reason == 7 && f.dst.isBroadcast());
  CHECK(parseFrame(p, 24, f) && f.reason == 0);  // no overread when the reason code is missing
  CHECK(!parseFrame(p, 23, f));
  CHECK(!parseFrame(nullptr, 100, f));
  p[1] = 0x40;
  CHECK(parseFrame(p, 26, f) && f.isDeauth() && f.reason == 0);  // 802.11w
  p[1] = 0; p[0] = 0xA0;
  CHECK(parseFrame(p, 26, f) && f.isDeauth());  // disassoc
  p[0] = 0x80;
  CHECK(parseFrame(p, 26, f) && !f.isDeauth());  // beacon
  p[0] = 0xD4;
  CHECK(!parseFrame(p, 26, f));  // ACK (control)
  p[0] = 0xC1;
  CHECK(!parseFrame(p, 26, f));  // invalid version
  p[0] = 0xC8;
  CHECK(parseFrame(p, 26, f) && !f.isDeauth());  // subtype 12 in a data frame is not a deauth
}

static void testDeauth() {
  DeauthDetector d;
  for (int i = 0; i < 9; i++) d.add(1000 + i, deauth(), -50, 6);
  CHECK(!d.alarm() && d.windowCount() == 9);
  d.add(1020, deauth(), -50, 6);
  CHECK(d.alarm() && d.takeAlarmStart() && !d.takeAlarmStart());
  CHECK(d.top().bssid == mac(1) && d.top().count == 10 && d.top().broadcast == 10 && d.top().reason == 7);
  d.tick(8000);
  CHECK(d.windowCount() == 0 && d.alarm());  // hold time
  d.tick(30000);
  CHECK(!d.alarm() && d.top().count == 0 && d.total() == 10);

  // Sparse, normal disconnects raise no alarm: 1 per second for 10 minutes.
  DeauthDetector n;
  for (int s = 0; s < 600; s++) n.add(s * 1000, deauth(1, false), -60, 1);
  CHECK(!n.alarm() && n.windowCount() == 5);

  // Old buckets do not come back after a long silence.
  DeauthDetector g;
  for (int i = 0; i < 20; i++) g.add(5000, deauth(), -50, 1);
  g.tick(5000 + 60000);
  CHECK(g.windowCount() == 0);
  int sum = 0;
  for (int i = 0; i < 60; i++) sum += g.history(i);
  CHECK(sum == 0);

  // More than 8 targets do not overflow the table; the busiest is found.
  DeauthDetector m;
  for (int i = 0; i < 50; i++) m.add(1000, deauth(77), -40, 3);
  for (int i = 0; i < 40; i++) m.add(1000, deauth(i), -40, 3);
  CHECK(m.top().bssid == mac(77));

  Frame beacon = deauth();
  beacon.subtype = SUB_BEACON;
  DeauthDetector b;
  for (int i = 0; i < 100; i++) b.add(1000, beacon, -40, 1);
  CHECK(!b.alarm() && b.total() == 0);
}

static void testChannels() {
  ChannelPlanner c;
  c.reset(0);
  CHECK(c.tick(0) && c.channel() == 1 && !c.tick(100));
  for (int i = 1; i <= 13; i++) CHECK(c.tick(i * 250));
  CHECK(c.channel() == 1);  // wraps after 13
  uint32_t t = 13 * 250 + 10;
  for (int i = 0; i < 3; i++) c.onDeauth(t, 1);
  CHECK(!c.tick(t + 4900) && c.channel() == 1);
  CHECK(c.tick(t + 5001) && c.channel() == 2);
  for (int i = 0; i < 9; i++) c.onDeauth(t + 5002, 1);  // late frame from the old channel
  CHECK(c.tick(t + 5300) && c.channel() == 3);
  c.lock(11);
  CHECK(c.tick(t + 5301) && c.channel() == 11 && !c.tick(t + 99999));
  c.lock(0);
  CHECK(c.tick(t + 100000) && c.channel() == 12);
  // millis() overflow
  ChannelPlanner w;
  w.reset(0xFFFFFF80u);
  w.tick(0xFFFFFF80u);
  CHECK(!w.tick(0xFFFFFFF0u) && w.tick(0x00000100u));
}

static Ap ap(const char* s, uint8_t b, Security sec) {
  Ap a{};
  strcpy(a.ssid, s);
  a.bssid = mac(b);
  a.channel = 1;
  a.rssi = -50;
  a.sec = sec;
  return a;
}

static void testRogue() {
  TrustedAp tr[1] = {{"Home", mac(1), Security::Wpa2}};
  Finding f[4];
  Ap ok[] = {ap("Home", 1, Security::Wpa2), ap("Neighbour", 2, Security::Wpa2)};
  CHECK(findRogues(ok, 2, tr, 1, f, 4) == 0);
  Ap twin[] = {ap("Home", 1, Security::Wpa2), ap("Home", 5, Security::Wpa2), ap("Home", 6, Security::Open)};
  CHECK(findRogues(twin, 3, tr, 1, f, 4) == 2);
  CHECK(f[0].kind == RogueKind::TrustedDowngrade && f[0].severity == Severity::High && f[0].ap.bssid == mac(6));
  CHECK(f[1].kind == RogueKind::TrustedNewBssid && f[1].severity == Severity::Warn);
  Ap spoof[] = {ap("Home", 1, Security::Open)};  // BSSID cloned as well
  CHECK(findRogues(spoof, 1, tr, 1, f, 4) == 1 && f[0].severity == Severity::High);
  Ap up[] = {ap("Home", 1, Security::Wpa3)};  // an upgrade is fine
  CHECK(findRogues(up, 1, tr, 1, f, 4) == 0);
  Ap mix[] = {ap("Cafe", 2, Security::Wpa2), ap("Cafe", 3, Security::Open)};
  CHECK(findRogues(mix, 2, nullptr, 0, f, 4) == 1 && f[0].kind == RogueKind::MixedSecurity && f[0].ap.bssid == mac(3));
  Ap open2[] = {ap("Hotel", 2, Security::Open), ap("Hotel", 3, Security::Open)};
  CHECK(findRogues(open2, 2, nullptr, 0, f, 4) == 0);
  Ap hidden[] = {ap("", 2, Security::Open), ap("", 3, Security::Wpa2)};
  CHECK(findRogues(hidden, 2, nullptr, 0, f, 4) == 0);
  Ap many[6] = {ap("Home", 11, Security::Wpa2), ap("Home", 12, Security::Wpa2), ap("Home", 13, Security::Wpa2),
                ap("Home", 14, Security::Wpa2), ap("Home", 15, Security::Wpa2), ap("Home", 16, Security::Open)};
  CHECK(findRogues(many, 6, tr, 1, f, 4) == 4 && f[0].severity == Severity::High);  // a full list keeps the important one
}

static BleKind kind(std::initializer_list<uint8_t> l) {
  BleInfo i;
  std::string s(l.begin(), l.end());
  parseAdv(reinterpret_cast<const uint8_t*>(s.data()), s.size(), i);
  return i.kind;
}

static void testBle() {
  CHECK(kind({2, 1, 6, 7, 0xFF, 0x4C, 0, 0x12, 2, 0, 0}) == BleKind::AppleFindMy);
  CHECK(kind({5, 0xFF, 0x4C, 0, 0x07, 0}) == BleKind::PopupApple);
  CHECK(kind({7, 0xFF, 0x4C, 0, 0x10, 2, 0x12, 0x07}) == BleKind::Other);  // 0x12 inside the value is not taken as a type
  CHECK(kind({4, 0xFF, 6, 0, 3}) == BleKind::PopupSwiftPair);
  CHECK(kind({4, 0xFF, 6, 0, 1}) == BleKind::Other);  // ordinary Windows device
  CHECK(kind({4, 0x16, 0x5A, 0xFD, 1}) == BleKind::SmartTag);
  CHECK(kind({3, 0x03, 0xED, 0xFE}) == BleKind::Tile);
  CHECK(kind({4, 0x16, 0xAA, 0xFE, 0x40}) == BleKind::GoogleFind);
  CHECK(kind({4, 0x16, 0xAA, 0xFE, 0x10}) == BleKind::Other);  // Eddystone URL
  CHECK(kind({6, 0x16, 0x2C, 0xFE, 1, 2, 3}) == BleKind::PopupFastPair);
  // Malformed packets
  CHECK(kind({}) == BleKind::Other);
  CHECK(kind({200, 0xFF, 0x4C, 0, 0x12}) == BleKind::Other);
  CHECK(kind({0, 0, 0}) == BleKind::Other);
  CHECK(kind({1, 0xFF}) == BleKind::Other);
  CHECK(kind({1, 0x16}) == BleKind::Other);
  // Robustness with random data (run under sanitizers)
  uint32_t r = 1;
  for (int n = 0; n < 200000; n++) {
    uint8_t b[31];
    for (auto& v : b) { r = r * 1103515245 + 12345; v = (r >> 16) & (n & 1 ? 0xFF : 0x1F); }
    uint8_t* h = new uint8_t[n % 32];
    memcpy(h, b, n % 32 > 31 ? 31 : n % 32);
    BleInfo i;
    parseAdv(h, n % 32, i);
    Frame f;
    parseFrame(h, n % 32, f);
    delete[] h;
  }

  BleSpamDetector s;
  for (int i = 0; i < 100; i++) s.add(1000, mac(1), BleKind::PopupApple);
  CHECK(!s.alarm(1000));  // repeats from one device
  for (int i = 0; i < 15; i++) s.add(2000 + i, mac(i + 10), BleKind::PopupFastPair);
  CHECK(s.alarm(2100) && !s.alarm(20000));
  BleSpamDetector q;
  for (int i = 0; i < 60; i++) q.add(1000, mac(i), BleKind::Other);
  CHECK(q.count(1000) == 0);

  BleTable t;
  BleInfo other{BleKind::Other, ""}, tag{BleKind::AppleFindMy, ""};
  t.upsert(0, mac(200), tag, -90);
  for (int i = 0; i < 100; i++) t.upsert(1 + i, mac(i), other, -40);
  CHECK(t.size() == BleTable::CAP && t.trackers() == 1 && t.sorted(0).addr == mac(200));
  t.expire(200000);
  CHECK(t.size() == 0);
}

static void testText() {
  char o[33];
  sanitize("Ağ\x01\x1b[2J", 8, o, sizeof o);
  CHECK(!strcmp(o, "Ağ??[2J"));
  sanitize("\xF0\x9F\x98\x80x", 5, o, sizeof o);
  CHECK(!strcmp(o, "?x"));  // emoji
  sanitize("\xC4", 1, o, sizeof o);
  CHECK(!strcmp(o, "?"));  // truncated UTF-8
  char s4[4];
  sanitize("abğ", 4, s4, sizeof s4);
  CHECK(!strcmp(s4, "ab"));  // character is not split
  char c[24];
  csvCell("=cmd|'x'!A1", c, sizeof c);
  CHECK(!strcmp(c, "\"'=cmd|'x'!A1\""));
  csvCell("a\"b", c, sizeof c);
  CHECK(!strcmp(c, "\"a\"\"b\""));
  csvCell("\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"\"", c, sizeof c);
  CHECK(strlen(c) < sizeof c && c[strlen(c) - 1] == '"' && strlen(c) % 2 == 0);
  CHECK(batteryPercent(3000) == 0 && batteryPercent(4200) == 100);
  int last = 0;
  for (int mv = 3200; mv < 4300; mv++) { const int p = batteryPercent(mv); CHECK(p >= last); last = p; }
}

static void testOui() {
  CHECK(lookupOui(Mac{{0x44, 0x19, 0xB6, 1, 2, 3}}).cls == OuiClass::Camera);  // Hikvision
  CHECK(!strcmp(lookupOui(Mac{{0x44, 0x19, 0xB6, 1, 2, 3}}).vendor, "Hikvision"));
  CHECK(lookupOui(Mac{{0x24, 0x0A, 0xC4, 1, 2, 3}}).cls == OuiClass::Module);  // Espressif
  CHECK(lookupOui(Mac{{0x46, 0x19, 0xB6, 1, 2, 3}}).cls == OuiClass::None);    // random MAC
  CHECK(lookupOui(Mac{{0, 0, 0, 0, 0, 0}}).cls == OuiClass::None);
  CHECK(lookupOui(Mac{{0xFC, 0xFF, 0xFF, 0, 0, 0}}).cls == OuiClass::None);
}

static const Mac CAM{{0x44, 0x19, 0xB6, 1, 2, 3}}, MOD{{0x24, 0x0A, 0xC4, 1, 2, 3}}, PHONE{{0x12, 0, 0, 1, 2, 3}};
static Frame data(const Mac& from, const Mac& to, bool up) {
  Frame f{};
  f.type = FrameType::Data;
  f.subtype = 8;
  f.src = from; f.dst = to; f.toDs = up; f.fromDs = !up;
  return f;
}
static Frame beacon(const Mac& from) {
  Frame f{};
  f.type = FrameType::Mgmt; f.subtype = SUB_BEACON; f.src = f.bssid = from;
  return f;
}
// One 13-channel sweep: traffic at the given KB/s while on the target channel
static uint32_t sweep(CamHunter& h, uint32_t now, const Mac& m, int up, int down, int turns) {
  for (int t = 0; t < turns; t++, now += 6500) {
    for (int k = 0; k < up * 500; k += 1000) h.add(now, data(m, mac(1), true), 1000, -50, 6);
    for (int k = 0; k < down * 500; k += 1000) h.add(now, data(mac(1), m, false), 1000, -40, 6);
    h.endVisit(now + 500, 6, 500);
    h.endVisit(now + 1000, 7, 500);
  }
  return now;
}

static void testCamera() {
  for (const char* s : {"MV012345678", "IPC_12AB", "IPC", "ipc-3", "HDWiFiCam-01", "GWIPC-998"}) CHECK(isCameraSsid(s));
  for (const char* s : {"", "M", "MV", "MV Rent", "MV12345", "MV123456x", "IPCO Hotel", "Cambridge", "Hotel_Guest", "Came"}) CHECK(!isCameraSsid(s));

  CamHunter h;
  sweep(h, 1000, mac(5), 60, 1, 3);
  CHECK(h.find(mac(5)) && h.find(mac(5))->level() == CamLevel::None);  // a short upload is not enough
  sweep(h, 30000, mac(5), 60, 1, 3);
  CHECK(h.find(mac(5))->streaming() && h.find(mac(5))->level() == CamLevel::Mid && h.find(mac(5))->rate > 40);
  sweep(h, 60000, mac(5), 0, 0, 6);
  CHECK(!h.find(mac(5))->streaming() && h.find(mac(5))->rate == 0);  // the stream ended
  h.clear(); sweep(h, 1000, mac(5), 20, 60, 8);
  CHECK(!h.find(mac(5))->streaming());  // watching video: download dominates
  h.clear(); sweep(h, 1000, PHONE, 60, 1, 8);
  CHECK(h.find(PHONE)->streaming() && h.find(PHONE)->level() == CamLevel::Low);  // random address
  h.clear(); sweep(h, 1000, MOD, 0, 0, 1); h.add(1, data(MOD, mac(1), true), 60, -50, 6);
  CHECK(h.find(MOD)->level() == CamLevel::Low);
  sweep(h, 1000, MOD, 40, 1, 6);
  CHECK(h.find(MOD)->level() == CamLevel::High);
  h.add(2, data(CAM, mac(1), true), 60, -50, 6);
  CHECK(h.find(CAM)->level() == CamLevel::Mid);
  h.add(3, beacon(mac(77)), 200, -50, 1, "MV012345678");
  CHECK(h.find(mac(77)) && h.find(mac(77))->ap && h.find(mac(77))->level() == CamLevel::Mid);
  h.add(3, beacon(mac(78)), 200, -50, 1, "Hotel");
  CHECK(!h.find(mac(78)));
  CamDevice out[40];
  int n = camSort(h, out, 40);
  CHECK(n == 3 && out[0].mac == MOD);
  CHECK(camSort(h, out, 1) == 1 && out[0].mac == MOD);

  // A hotel router sends data to everyone: not a camera
  h.clear();
  for (int t = 0; t < 8; t++) {
    for (int k = 0; k < 100; k++) { h.add(t * 6500, data(mac(1), mac(9), false), 1400, -40, 6); h.add(t * 6500, data(MOD, mac(9), false), 1400, -40, 6); }
    h.endVisit(t * 6500 + 500, 6, 500);
  }
  CHECK(!h.find(mac(1)) && h.find(MOD)->level() == CamLevel::Low);

  // "Constant" needs at least 15 s even when the channel is locked
  h.clear();
  for (int t = 0; t < 26; t++) {
    for (int k = 0; k < 30; k++) h.add(t * 500, data(mac(5), mac(1), true), 1000, -50, 6);
    h.endVisit(t * 500 + 500, 6, 500);
  }
  CHECK(!h.find(mac(5))->streaming());

  // Crowded: the table does not overflow, silent entries make room, cameras always get in
  h.clear();
  for (int i = 0; i < 200; i++) h.add(1000, data(mac(i), mac(1), true), 100, -60, 6);
  CHECK(h.size() == CamHunter::CAP && !h.find(mac(150)));
  h.add(1001, data(CAM, mac(1), true), 100, -90, 6);
  CHECK(h.size() == CamHunter::CAP && h.find(CAM));
  h.add(40000, data(mac(150), mac(1), true), 100, -60, 6);
  CHECK(h.find(mac(150)) && h.find(CAM));
  h.clear(); h.add(1, data(mac(3), mac(1), true), 100, -90, 6);
  CHECK(!h.size());  // too weak
  // Weak leakage into a neighbouring channel does not change the channel
  h.add(100, data(mac(4), mac(1), true), 100, -50, 6); h.add(200, data(mac(4), mac(1), true), 100, -60, 7);
  CHECK(h.find(mac(4))->channel == 6);
}

static CamTest motionRun(const int (&k)[6]) {
  MotionTest t;
  const uint32_t t0 = 0xFFFFF000u;  // must survive millis() overflow
  t.start(t0);
  CHECK(t.phase(t0) == -1 && !t.done(t0) && t.phase(t0 + 4000) == 0 && MotionTest::moving(t.phase(t0 + 11000)));
  for (uint32_t i = 0; i < 46000; i += 10) {
    const int p = t.phase(t0 + i);
    if (p >= 0 && p < 6) t.add(t0 + i, k[p] * 10);
  }
  CHECK(t.done(t0 + 46000) && t.remainingMs(t0 + 46000) == 0);
  return t.result();
}

static void testMotion() {
  CHECK(motionRun({40, 80, 42, 75, 39, 90}) == CamTest::Reacts);
  CHECK(motionRun({0, 30, 0, 25, 0, 40}) == CamTest::Reacts);  // motion-activated camera
  CHECK(motionRun({40, 80, 42, 41, 39, 90}) == CamTest::NoReaction);  // one round did not match
  CHECK(motionRun({50, 52, 49, 51, 50, 50}) == CamTest::NoReaction);
  CHECK(motionRun({1, 1, 0, 1, 1, 1}) == CamTest::NoData);
}

static void testSsid() {
  uint8_t p[60] = {0x80};
  p[36] = 0; p[37] = 3; memcpy(p + 38, "MVx", 3);
  const char* s = nullptr;
  CHECK(frameSsid(p, 41, s) == 3 && !memcmp(s, "MVx", 3));
  CHECK(!frameSsid(p, 40, s) && !frameSsid(p, 37, s) && !frameSsid(p, 10, s));
  p[37] = 0; CHECK(!frameSsid(p, 60, s));
  p[37] = 33; CHECK(!frameSsid(p, 60, s) );
  uint32_t r = 7;
  for (int i = 0; i < 20000; i++) {
    uint8_t q[80];
    for (uint8_t& v : q) v = (r = r * 1664525 + 1013904223) >> 24;
    uint8_t* heap = new uint8_t[i % 80 + 1];
    memcpy(heap, q, i % 80 + 1);
    const size_t n = frameSsid(heap, i % 80 + 1, s);
    if (n > 32) fails++;
    delete[] heap;
  }
}

int main() {
  testFrames(); testDeauth(); testChannels(); testRogue(); testBle(); testText(); testOui(); testCamera(); testMotion(); testSsid();
  printf("%d checks, %d failures\n", checks, fails);
  return fails ? 1 : 0;
}
