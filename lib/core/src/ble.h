// Bluetooth LE advertisement classification: trackers and popup spam.
#pragma once
#include "frames.h"

namespace core {

enum class BleKind : uint8_t {
  Other,
  // Trackers
  AppleFindMy, SmartTag, Tile, GoogleFind, Dult,
  // Packets that can open popups on phones (used by spam tools)
  PopupApple, PopupFastPair, PopupSwiftPair,
};
bool isTracker(BleKind k);
bool isPopup(BleKind k);
const char* bleKindText(BleKind k);

struct BleInfo {
  BleKind kind;
  char name[25];
};
void parseAdv(const uint8_t* p, size_t len, BleInfo& out);

struct BleDevice {
  Mac addr;
  BleInfo info;
  int8_t rssi;
  uint32_t firstMs, lastMs;
};

class BleTable {
 public:
  static constexpr int CAP = 48;
  static constexpr uint32_t EXPIRE_MS = 60000;
  void clear() { n_ = 0; }
  // Returns true for a new device.
  bool upsert(uint32_t nowMs, const Mac& a, const BleInfo& i, int8_t rssi);
  void expire(uint32_t nowMs);
  int size() const { return n_; }
  int trackers() const;
  // Trackers first, then by signal strength.
  const BleDevice& sorted(int i) const { return d_[order_[i]]; }
  void sort();

 private:
  BleDevice d_[CAP];
  uint8_t order_[CAP];
  int n_ = 0;
};

// Popup packets from many different addresses in a short time = spam.
class BleSpamDetector {
 public:
  static constexpr uint32_t WINDOW_MS = 10000;
  static constexpr int THRESHOLD = 15;
  void reset() { *this = BleSpamDetector(); }
  void add(uint32_t nowMs, const Mac& a, BleKind k);
  int count(uint32_t nowMs) const;
  bool alarm(uint32_t nowMs) const { return count(nowMs) >= THRESHOLD; }

 private:
  static constexpr int CAP = 64;
  struct E { Mac a; uint32_t t; bool used = false; };
  E e_[CAP];
  int head_ = 0;
};

}  // namespace core
