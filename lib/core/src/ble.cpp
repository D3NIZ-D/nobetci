#include "ble.h"

#include <string.h>

#include "text.h"

namespace core {

bool isTracker(BleKind k) { return k >= BleKind::AppleFindMy && k <= BleKind::Dult; }
bool isPopup(BleKind k) { return k >= BleKind::PopupApple; }

const char* bleKindText(BleKind k) {
  switch (k) {
    case BleKind::AppleFindMy: return "Apple Find My (AirTag?)";
    case BleKind::SmartTag: return "Samsung SmartTag";
    case BleKind::Tile: return "Tile";
    case BleKind::GoogleFind: return "Google Find Hub";
    case BleKind::Dult: return "Tracker";
    case BleKind::PopupApple: return "Apple pairing";
    case BleKind::PopupFastPair: return "Google Fast Pair";
    case BleKind::PopupSwiftPair: return "Windows Swift Pair";
    default: return "Bluetooth device";
  }
}

static BleKind classifyManufacturer(const uint8_t* d, size_t n) {
  if (n < 3) return BleKind::Other;
  const uint16_t company = d[0] | (d[1] << 8);
  if (company == 0x0006 && d[2] == 0x03) return BleKind::PopupSwiftPair;
  if (company == 0x004C) {
    // Apple data is a sequence of (type, length, value) entries.
    BleKind k = BleKind::Other;
    for (size_t i = 2; i + 1 < n; i += 2 + d[i + 1]) {
      if (d[i] == 0x12) return BleKind::AppleFindMy;
      if (d[i] == 0x07 || d[i] == 0x0F) k = BleKind::PopupApple;
    }
    return k;
  }
  return BleKind::Other;
}

static BleKind classifyService(uint16_t uuid, const uint8_t* d, size_t n) {
  switch (uuid) {
    case 0xFD5A: return BleKind::SmartTag;
    case 0xFEED: return BleKind::Tile;
    case 0xFCB2: return BleKind::Dult;
    case 0xFE2C: return BleKind::PopupFastPair;
    case 0xFEAA:  // Eddystone; 0x40/0x41 frames belong to Google's finder network
      return (n >= 1 && (d[0] == 0x40 || d[0] == 0x41)) ? BleKind::GoogleFind : BleKind::Other;
    default: return BleKind::Other;
  }
}

void parseAdv(const uint8_t* p, size_t len, BleInfo& out) {
  out.kind = BleKind::Other;
  out.name[0] = 0;
  auto consider = [&](BleKind k) {
    // A tracker match always wins.
    if (k != BleKind::Other && !isTracker(out.kind)) out.kind = k;
  };
  size_t i = 0;
  while (i + 1 < len) {
    const size_t l = p[i];
    if (l == 0 || i + 1 + l > len) break;
    const uint8_t type = p[i + 1];
    const uint8_t* d = p + i + 2;
    const size_t n = l - 1;
    switch (type) {
      case 0x08:
      case 0x09: sanitize(reinterpret_cast<const char*>(d), n, out.name, sizeof(out.name)); break;
      case 0xFF: consider(classifyManufacturer(d, n)); break;
      case 0x16:
        if (n >= 2) consider(classifyService(d[0] | (d[1] << 8), d + 2, n - 2));
        break;
      case 0x02:
      case 0x03:
        for (size_t j = 0; j + 1 < n; j += 2) consider(classifyService(d[j] | (d[j + 1] << 8), nullptr, 0));
        break;
    }
    i += 1 + l;
  }
}

bool BleTable::upsert(uint32_t now, const Mac& a, const BleInfo& info, int8_t rssi) {
  for (int i = 0; i < n_; i++) {
    BleDevice& d = d_[i];
    if (!(d.addr == a)) continue;
    d.lastMs = now;
    d.rssi = static_cast<int8_t>((d.rssi * 3 + rssi) / 4);  // smooth out jitter
    if (info.kind != BleKind::Other) d.info.kind = info.kind;
    if (info.name[0]) memcpy(d.info.name, info.name, sizeof(info.name));
    return false;
  }
  int slot = n_;
  if (n_ < CAP) {
    n_++;
  } else {  // evict the oldest non-tracker first
    slot = 0;
    auto worse = [&](int x, int y) {
      const bool tx = isTracker(d_[x].info.kind), ty = isTracker(d_[y].info.kind);
      if (tx != ty) return !tx;
      return now - d_[x].lastMs > now - d_[y].lastMs;
    };
    for (int i = 1; i < n_; i++)
      if (worse(i, slot)) slot = i;
  }
  d_[slot] = {a, info, rssi, now, now};
  sort();
  return true;
}

void BleTable::expire(uint32_t now) {
  int w = 0;
  for (int i = 0; i < n_; i++)
    if (now - d_[i].lastMs <= EXPIRE_MS) d_[w++] = d_[i];
  n_ = w;
  sort();
}

int BleTable::trackers() const {
  int c = 0;
  for (int i = 0; i < n_; i++) c += isTracker(d_[i].info.kind);
  return c;
}

void BleTable::sort() {
  for (int i = 0; i < n_; i++) {
    int j = i;
    auto before = [&](int x, int y) {
      const bool tx = isTracker(d_[x].info.kind), ty = isTracker(d_[y].info.kind);
      return tx != ty ? tx : d_[x].rssi > d_[y].rssi;
    };
    while (j > 0 && before(i, order_[j - 1])) {
      order_[j] = order_[j - 1];
      j--;
    }
    order_[j] = i;
  }
}

void BleSpamDetector::add(uint32_t now, const Mac& a, BleKind k) {
  if (!isPopup(k)) return;
  for (E& e : e_)
    if (e.used && e.a == a) return;  // repeats from the same device are not spam
  e_[head_].a = a;
  e_[head_].t = now;
  e_[head_].used = true;
  head_ = (head_ + 1) % CAP;
}

int BleSpamDetector::count(uint32_t now) const {
  int c = 0;
  for (const E& e : e_) c += e.used && now - e.t <= WINDOW_MS;
  return c;
}

}  // namespace core
