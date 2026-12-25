// Deauth/disassoc flood detection and channel hopping.
#pragma once
#include "frames.h"

namespace core {

class DeauthDetector {
 public:
  static constexpr int WINDOW_S = 5;      // window length (s)
  static constexpr int THRESHOLD = 10;    // this many frames in the window = alarm
  static constexpr int HISTORY_S = 60;    // chart length (s)
  static constexpr uint32_t HOLD_MS = 10000;  // alarm hold after the last burst

  void reset();
  // Time only moves forward; call tick() on every loop.
  void tick(uint32_t nowMs);
  void add(uint32_t nowMs, const Frame& f, int8_t rssi, uint8_t channel);

  int windowCount() const;
  bool alarm() const { return alarm_; }
  // Returns true once when an alarm starts (for logging).
  bool takeAlarmStart();
  uint32_t total() const { return total_; }
  uint16_t history(int secondsAgo) const;

  // Most targeted network in the window. count == 0 means no data.
  struct Target {
    Mac bssid{};
    uint16_t count = 0;
    uint16_t broadcast = 0;
    uint16_t reason = 0;
    int8_t rssi = 0;
    uint8_t channel = 0;
  };
  Target top() const;

 private:
  static constexpr int MAX_TARGETS = 8;
  uint16_t hist_[HISTORY_S] = {};
  uint32_t sec_ = 0;
  bool started_ = false;
  bool alarm_ = false;
  bool alarmStart_ = false;
  uint32_t lastBusyMs_ = 0;
  uint32_t total_ = 0;
  Target targets_[MAX_TARGETS];
  int nTargets_ = 0;
};

// Hops over 1-13; stays to measure when a channel shows deauth activity.
class ChannelPlanner {
 public:
  static constexpr uint32_t DWELL_MS = 250;
  static constexpr uint32_t STICKY_MS = 5000;
  static constexpr int STICKY_FRAMES = 3;

  void reset(uint32_t nowMs);
  void lock(uint8_t ch);  // 0 = automatic
  uint8_t locked() const { return locked_; }
  uint8_t channel() const { return ch_; }
  void onDeauth(uint32_t nowMs, uint8_t channel);
  bool tick(uint32_t nowMs);  // true when the channel changed

 private:
  uint8_t ch_ = 1;
  uint8_t locked_ = 0;
  bool dirty_ = true;
  int seen_ = 0;
  uint32_t until_ = 0;
};

}  // namespace core
