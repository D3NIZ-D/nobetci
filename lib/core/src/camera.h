// Hidden camera search: brand, network name and the behaviour of encrypted traffic.
// Packet contents are never inspected; only who sends how much is measured.
#pragma once
#include "frames.h"
#include "oui.h"

namespace core {

// Names cameras use for their setup/direct-connect networks (V380: MV+digits, IPC_...).
bool isCameraSsid(const char* ssid);

enum class CamLevel : uint8_t { None, Low, Mid, High };
enum class CamTest : uint8_t { NotRun, NoData, NoReaction, Reacts };

struct CamDevice {
  Mac mac;
  OuiMatch oui;
  char ssid[33];
  bool ap;        // broadcasts its own network
  int8_t rssi;
  uint8_t channel;
  uint32_t lastMs;
  uint32_t homeMs;  // last heard on its home channel
  uint32_t up, down;  // bytes in the current visit
  uint16_t rate;    // approximate KB/s, only what could be heard
  uint8_t hist;     // recent measurements: 1 = video-like upload
  uint32_t pushMs;
  bool pushed;
  CamTest test;
  CamLevel logged;

  bool known() const { return oui.cls == OuiClass::Camera || ssid[0]; }
  bool streaming() const;
  CamLevel level() const;
};

class CamHunter {
 public:
  static constexpr int CAP = 64;
  static constexpr int MIN_RSSI = -85;          // weaker devices without any sign are not tracked
  static constexpr uint32_t STREAM_KBS = 12;    // ~100 kbit/s
  static constexpr uint32_t PUSH_MS = 5000;     // minimum time between measurements
  static constexpr uint32_t STALE_MS = 20000;

  void clear() { n_ = 0; }
  void add(uint32_t now, const Frame& f, size_t len, int8_t rssi, uint8_t ch, const char* ssid = "");
  // The visit to a channel ended: converts collected bytes to a rate.
  void endVisit(uint32_t now, uint8_t ch, uint32_t dwellMs);
  CamDevice* find(const Mac& m);
  int size() const { return n_; }
  const CamDevice& at(int i) const { return d_[i]; }

 private:
  CamDevice* get(uint32_t now, const Mac& m, const OuiMatch& o, bool known, int8_t rssi, uint8_t ch);
  CamDevice d_[CAP];
  int n_ = 0;
};

// Sorts devices that show any sign by importance and returns their count.
int camSort(const CamHunter& h, CamDevice* out, int maxOut);

// Three rounds of "stay still / move". A camera sends more data when the picture changes.
class MotionTest {
 public:
  static constexpr uint32_t PREP_MS = 4000, PHASE_MS = 7000, SKIP_MS = 1500;
  static constexpr int PHASES = 6;
  static constexpr float MIN_KBS = 3.0f, RATIO = 1.3f;

  void start(uint32_t now);
  void add(uint32_t now, uint32_t bytes);
  int phase(uint32_t now) const;  // -1 get ready, 0..5, 6 finished
  static bool moving(int phase) { return phase & 1; }
  uint32_t remainingMs(uint32_t now) const;
  bool done(uint32_t now) const { return phase(now) >= PHASES; }
  float rate(int phase) const { return bytes_[phase] / float(PHASE_MS - SKIP_MS); }
  CamTest result() const;

 private:
  uint32_t start_ = 0;
  uint32_t bytes_[PHASES] = {};
};

}  // namespace core
