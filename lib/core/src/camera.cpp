#include "camera.h"

#include <ctype.h>
#include <string.h>

namespace core {

static bool startsWith(const char* s, const char* p) {
  for (; *p; s++, p++)
    if (toupper(static_cast<unsigned char>(*s)) != *p) return false;
  return true;
}

bool isCameraSsid(const char* s) {
  if (s[0] == 'M' && s[1] == 'V') {
    int d = 0;
    while (isdigit(static_cast<unsigned char>(s[2 + d]))) d++;
    if (d >= 6 && !s[2 + d]) return true;
  }
  if (startsWith(s, "IPC")) {
    const unsigned char c = s[3];
    if (!c || c == '_' || c == '-' || isdigit(c)) return true;
  }
  static const char* const parts[] = {"IPCAM", "IP-CAM", "IP_CAM", "GWIPC", "WIFICAM", "WIFI-CAM", "WIFI_CAM", "SPYCAM", "MINICAM"};
  for (; *s; s++)
    for (const char* p : parts)
      if (startsWith(s, p)) return true;
  return false;
}

bool CamDevice::streaming() const {
  int c = 0;
  for (int i = 0; i < 6; i++) c += (hist >> i) & 1;
  return c >= 4;
}

CamLevel CamDevice::level() const {
  if (test == CamTest::Reacts) return CamLevel::High;
  const bool s = streaming();
  if (known()) return s ? CamLevel::High : CamLevel::Mid;
  // Bulbs and sockets do not upload constantly; a module sending video-like traffic is most likely a camera.
  if (oui.cls == OuiClass::Module) return s ? CamLevel::High : CamLevel::Low;
  if (s) return mac.isLocal() ? CamLevel::Low : CamLevel::Mid;  // random address: most likely a phone
  return CamLevel::None;
}

CamDevice* CamHunter::find(const Mac& m) {
  for (int i = 0; i < n_; i++)
    if (d_[i].mac == m) return &d_[i];
  return nullptr;
}

CamDevice* CamHunter::get(uint32_t now, const Mac& m, const OuiMatch& o, bool known, int8_t rssi, uint8_t ch) {
  CamDevice* d = find(m);
  if (d) {
    if (d->channel == ch) {
      d->homeMs = now;
      d->rssi = static_cast<int8_t>((d->rssi * 3 + rssi) / 4);
    } else if (now - d->homeMs > 15000 || rssi > d->rssi + 8) {  // leakage into a neighbouring channel must not change the home channel
      d->channel = ch;
      d->homeMs = now;
      d->rssi = rssi;
      d->up = d->down = 0;
    }
    d->lastMs = now;
    return d;
  }
  if (n_ < CAP) {
    d = &d_[n_++];
  } else {
    // Full: evict a long-silent device without signs; for a camera candidate, evict the least important entry.
    for (int i = 0; i < n_; i++) {
      const CamLevel l = d_[i].level();
      const bool idle = l == CamLevel::None && now - d_[i].lastMs > STALE_MS;
      if (!idle && !(known && l <= CamLevel::Low)) continue;
      if (!d || l < d->level() || (l == d->level() && now - d_[i].lastMs > now - d->lastMs)) d = &d_[i];
    }
    if (!d) return nullptr;
  }
  *d = CamDevice{};
  d->mac = m;
  d->oui = o;
  d->rssi = rssi;
  d->channel = ch;
  d->lastMs = d->homeMs = now;
  return d;
}

void CamHunter::add(uint32_t now, const Frame& f, size_t len, int8_t rssi, uint8_t ch, const char* ssid) {
  if (f.src.isMulticast()) return;
  const OuiMatch o = lookupOui(f.src);
  const bool beacon = f.type == FrameType::Mgmt && (f.subtype == SUB_BEACON || f.subtype == SUB_PROBE_RESP);
  const bool camSsid = beacon && isCameraSsid(ssid);
  const bool known = o.cls == OuiClass::Camera || camSsid;

  if (f.type == FrameType::Mgmt) {
    if (!known && o.cls == OuiClass::None) return;
    CamDevice* d = get(now, f.src, o, known, rssi, ch);
    if (!d) return;
    if (beacon) d->ap = true;
    if (camSsid && !d->ssid[0]) {
      strncpy(d->ssid, ssid, sizeof d->ssid - 1);
      d->ssid[sizeof d->ssid - 1] = 0;
    }
    return;
  }
  if (f.toDs && f.fromDs) return;  // mesh backhaul

  if (f.fromDs) {
    // The access point is sending: count it as download for the receiving station.
    if (CamDevice* sta = find(f.dst)) sta->down += len;
    CamDevice* d = find(f.src);
    if (!d && o.cls != OuiClass::None) d = get(now, f.src, o, known, rssi, ch);
    if (d) {
      d->ap = true;
      d = get(now, f.src, o, known, rssi, ch);
      if (d && d->known()) d->up += len;  // camera streaming over its own network
    }
    return;
  }
  if (o.cls == OuiClass::None && rssi < MIN_RSSI && !find(f.src)) return;
  CamDevice* d = get(now, f.src, o, known, rssi, ch);
  if (d) d->up += len;
}

void CamHunter::endVisit(uint32_t now, uint8_t ch, uint32_t dwell) {
  for (int i = 0; i < n_; i++) {
    CamDevice& d = d_[i];
    if (d.channel == ch && dwell) {
      const uint32_t r = d.up / dwell;
      d.rate = static_cast<uint16_t>((d.rate + (r > 60000 ? 60000 : r) + 1) / 2);
      if (!r && d.rate == 1) d.rate = 0;
      if (!d.pushed || now - d.pushMs >= PUSH_MS) {
        d.hist = static_cast<uint8_t>((d.hist << 1) | (r >= STREAM_KBS && d.up >= d.down * 3));
        d.pushMs = now;
        d.pushed = true;
      }
    }
    d.up = d.down = 0;
  }
}

int camSort(const CamHunter& h, CamDevice* out, int maxOut) {
  auto before = [](const CamDevice& a, const CamDevice& b) {
    if (a.level() != b.level()) return a.level() > b.level();
    if (a.streaming() != b.streaming()) return a.streaming();
    return a.rssi > b.rssi;
  };
  int n = 0;
  for (int i = 0; i < h.size(); i++) {
    const CamDevice& x = h.at(i);
    if (x.level() == CamLevel::None) continue;
    int j = n;
    if (n == maxOut) {
      if (!before(x, out[n - 1])) continue;
      j = n - 1;
    } else {
      n++;
    }
    for (; j > 0 && before(x, out[j - 1]); j--) out[j] = out[j - 1];
    out[j] = x;
  }
  return n;
}

void MotionTest::start(uint32_t now) {
  start_ = now;
  memset(bytes_, 0, sizeof bytes_);
}

int MotionTest::phase(uint32_t now) const {
  const uint32_t t = now - start_;
  if (t < PREP_MS) return -1;
  const uint32_t p = (t - PREP_MS) / PHASE_MS;
  return p >= PHASES ? PHASES : static_cast<int>(p);
}

uint32_t MotionTest::remainingMs(uint32_t now) const {
  const uint32_t t = now - start_;
  if (t < PREP_MS) return PREP_MS - t;
  return done(now) ? 0 : PHASE_MS - (t - PREP_MS) % PHASE_MS;
}

void MotionTest::add(uint32_t now, uint32_t bytes) {
  const int p = phase(now);
  // The start of each phase is skipped: encoder and human reactions lag.
  if (p < 0 || p >= PHASES || PHASE_MS - remainingMs(now) < SKIP_MS) return;
  bytes_[p] += bytes;
}

CamTest MotionTest::result() const {
  float still = 0, move = 1e9f, sum = 0;
  for (int i = 0; i < PHASES; i++) {
    const float r = rate(i);
    sum += r;
    if (moving(i)) { if (r < move) move = r; }
    else if (r > still) still = r;
  }
  if (move >= MIN_KBS && move >= still * RATIO) return CamTest::Reacts;
  return sum / PHASES < MIN_KBS ? CamTest::NoData : CamTest::NoReaction;
}

}  // namespace core
