#include "rogue.h"

#include <string.h>

namespace core {

const char* securityText(Security s) {
  switch (s) {
    case Security::Open: return "Open";
    case Security::Wep: return "WEP";
    case Security::Wpa: return "WPA";
    case Security::Wpa2: return "WPA2";
    case Security::Wpa3: return "WPA3";
    case Security::Enterprise: return "Enterprise";
    default: return "Unknown";
  }
}

const char* severityText(Severity s) {
  switch (s) {
    case Severity::High: return "HIGH";
    case Severity::Warn: return "WARN";
    default: return "INFO";
  }
}

const char* rogueText(RogueKind k) {
  switch (k) {
    case RogueKind::TrustedDowngrade: return "Trusted name, weaker security";
    case RogueKind::TrustedNewBssid: return "Unknown access point";
    default: return "Same name, open and encrypted";
  }
}

static int rank(Security s) {
  switch (s) {
    case Security::Open: return 0;
    case Security::Wep: return 1;
    case Security::Wpa: return 2;
    case Security::Wpa2: return 3;
    case Security::Wpa3:
    case Security::Enterprise: return 4;
    default: return -1;
  }
}

int findRogues(const Ap* aps, int nAps, const TrustedAp* trusted, int nTrusted, Finding* out, int maxOut) {
  int n = 0;
  auto push = [&](RogueKind k, Severity s, const Ap& ap) {
    if (n < maxOut) {
      out[n++] = {k, s, ap};
      return;
    }
    // When full, replace a less important finding.
    int low = 0;
    for (int i = 1; i < n; i++)
      if (out[i].severity < out[low].severity) low = i;
    if (n && out[low].severity < s) out[low] = {k, s, ap};
  };

  for (int i = 0; i < nAps; i++) {
    const Ap& ap = aps[i];
    if (!ap.ssid[0]) continue;  // hidden networks have no name to compare

    bool nameTrusted = false, bssidTrusted = false;
    int best = -1;
    for (int t = 0; t < nTrusted; t++) {
      if (strcmp(trusted[t].ssid, ap.ssid) != 0) continue;
      nameTrusted = true;
      if (rank(trusted[t].sec) > best) best = rank(trusted[t].sec);
      if (trusted[t].bssid == ap.bssid) bssidTrusted = true;
    }

    if (nameTrusted) {
      const int r = rank(ap.sec);
      if (r >= 0 && r < best) {
        // Even with an identical address: a BSSID is trivial to spoof.
        push(RogueKind::TrustedDowngrade, r <= 1 ? Severity::High : Severity::Warn, ap);
      } else if (!bssidTrusted) {
        // Could be a mesh node or second router, so not an alarm by itself.
        push(RogueKind::TrustedNewBssid, Severity::Warn, ap);
      }
      continue;
    }

    if (ap.sec == Security::Open) {
      for (int j = 0; j < nAps; j++) {
        if (j != i && rank(aps[j].sec) > 0 && strcmp(aps[j].ssid, ap.ssid) == 0) {
          push(RogueKind::MixedSecurity, Severity::Warn, ap);
          break;
        }
      }
    }
  }

  // Order by severity (stable insertion sort).
  for (int i = 1; i < n; i++) {
    const Finding f = out[i];
    int j = i - 1;
    while (j >= 0 && out[j].severity < f.severity) {
      out[j + 1] = out[j];
      j--;
    }
    out[j + 1] = f;
  }
  return n;
}

}  // namespace core
