// Signs of a rogue access point (evil twin).
#pragma once
#include "frames.h"

namespace core {

enum class Security : uint8_t { Open, Wep, Wpa, Wpa2, Wpa3, Enterprise, Unknown };
const char* securityText(Security s);

struct Ap {
  char ssid[33];
  Mac bssid;
  uint8_t channel;
  int8_t rssi;
  Security sec;
};

struct TrustedAp {
  char ssid[33];
  Mac bssid;
  Security sec;
};

enum class Severity : uint8_t { Info, Warn, High };
const char* severityText(Severity s);

enum class RogueKind : uint8_t {
  TrustedDowngrade,  // trusted name broadcast with open/weak security
  TrustedNewBssid,   // trusted name from an unknown device
  MixedSecurity,     // same name both encrypted and open
};
const char* rogueText(RogueKind k);

struct Finding {
  RogueKind kind;
  Severity severity;
  Ap ap;
};

// Writes findings ordered by severity and returns their count.
int findRogues(const Ap* aps, int nAps, const TrustedAp* trusted, int nTrusted, Finding* out, int maxOut);

}  // namespace core
