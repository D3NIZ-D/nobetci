#include "deauth.h"

#include <string.h>

namespace core {

void DeauthDetector::reset() { *this = DeauthDetector(); }

void DeauthDetector::tick(uint32_t nowMs) {
  const uint32_t s = nowMs / 1000;
  if (!started_) {
    started_ = true;
    sec_ = s;
  }
  // Clear the buckets of elapsed seconds.
  uint32_t gap = s - sec_;
  if (gap > HISTORY_S) gap = HISTORY_S;
  for (uint32_t i = 0; i < gap; i++) hist_[(s - i) % HISTORY_S] = 0;
  sec_ = s;

  if (windowCount() >= THRESHOLD) {
    lastBusyMs_ = nowMs;
    if (!alarm_) alarm_ = alarmStart_ = true;
  } else if (alarm_ && nowMs - lastBusyMs_ > HOLD_MS) {
    alarm_ = false;
  }
  if (!alarm_ && windowCount() == 0) nTargets_ = 0;
}

void DeauthDetector::add(uint32_t nowMs, const Frame& f, int8_t rssi, uint8_t channel) {
  if (!f.isDeauth()) return;
  tick(nowMs);
  uint16_t& cell = hist_[sec_ % HISTORY_S];
  if (cell < 0xFFFF) cell++;
  total_++;

  Target* t = nullptr;
  for (int i = 0; i < nTargets_; i++)
    if (targets_[i].bssid == f.bssid) t = &targets_[i];
  if (!t) {
    if (nTargets_ < MAX_TARGETS) {
      t = &targets_[nTargets_++];
    } else {  // table full: replace the weakest entry
      t = &targets_[0];
      for (int i = 1; i < nTargets_; i++)
        if (targets_[i].count < t->count) t = &targets_[i];
    }
    *t = Target();
    t->bssid = f.bssid;
  }
  if (t->count < 0xFFFF) t->count++;
  if (f.dst.isBroadcast() && t->broadcast < 0xFFFF) t->broadcast++;
  t->reason = f.reason;
  t->rssi = rssi;
  t->channel = channel;
  tick(nowMs);
}

int DeauthDetector::windowCount() const {
  int n = 0;
  for (int i = 0; i < WINDOW_S; i++) n += history(i);
  return n;
}

uint16_t DeauthDetector::history(int ago) const {
  if (ago < 0 || ago >= HISTORY_S || static_cast<uint32_t>(ago) > sec_) return 0;
  return hist_[(sec_ - ago) % HISTORY_S];
}

bool DeauthDetector::takeAlarmStart() {
  const bool v = alarmStart_;
  alarmStart_ = false;
  return v;
}

DeauthDetector::Target DeauthDetector::top() const {
  Target best;
  for (int i = 0; i < nTargets_; i++)
    if (targets_[i].count > best.count) best = targets_[i];
  return best;
}

void ChannelPlanner::reset(uint32_t nowMs) {
  ch_ = locked_ ? locked_ : 1;
  seen_ = 0;
  until_ = nowMs + DWELL_MS;
  dirty_ = true;
}

void ChannelPlanner::lock(uint8_t ch) {
  locked_ = ch > 13 ? 0 : ch;
  if (locked_ && ch_ != locked_) {
    ch_ = locked_;
    dirty_ = true;
  }
}

void ChannelPlanner::onDeauth(uint32_t nowMs, uint8_t channel) {
  if (channel != ch_) return;  // stale frame from the previous channel
  if (++seen_ >= STICKY_FRAMES) {
    until_ = nowMs + STICKY_MS;
    seen_ = STICKY_FRAMES;
  }
}

bool ChannelPlanner::tick(uint32_t nowMs) {
  if (!locked_ && static_cast<int32_t>(nowMs - until_) >= 0) {
    ch_ = ch_ % 13 + 1;
    seen_ = 0;
    until_ = nowMs + DWELL_MS;
    dirty_ = true;
  }
  const bool d = dirty_;
  dirty_ = false;
  return d;
}

}  // namespace core
