#include "frames.h"

#include <stdio.h>
#include <string.h>

namespace core {

bool Mac::operator==(const Mac& o) const { return memcmp(b, o.b, 6) == 0; }

bool Mac::isBroadcast() const {
  for (uint8_t v : b)
    if (v != 0xFF) return false;
  return true;
}

void Mac::format(char out[18]) const {
  snprintf(out, 18, "%02X:%02X:%02X:%02X:%02X:%02X", b[0], b[1], b[2], b[3], b[4], b[5]);
}

bool parseFrame(const uint8_t* p, size_t len, Frame& out) {
  if (!p || len < 24) return false;
  if ((p[0] & 0x03) != 0) return false;  // protocol version must be 0
  out.type = static_cast<FrameType>((p[0] >> 2) & 0x03);
  out.subtype = p[0] >> 4;
  if (out.type != FrameType::Mgmt && out.type != FrameType::Data) return false;
  memcpy(out.dst.b, p + 4, 6);
  memcpy(out.src.b, p + 10, 6);
  memcpy(out.bssid.b, p + 16, 6);
  out.toDs = p[1] & 0x01;
  out.fromDs = p[1] & 0x02;
  out.reason = 0;
  const bool isProtected = p[1] & 0x40;  // reason code is unreadable when protected by 802.11w
  if (out.isDeauth() && !isProtected && len >= 26) out.reason = p[24] | (p[25] << 8);
  return true;
}

size_t frameSsid(const uint8_t* p, size_t len, const char*& ssid) {
  size_t i = 36;  // 24-byte header + 12 bytes of fixed fields
  while (i + 2 <= len) {
    const uint8_t id = p[i], n = p[i + 1];
    if (i + 2 + n > len) return 0;
    if (id == 0) {
      if (n > 32 || !n || !p[i + 2]) return 0;
      ssid = reinterpret_cast<const char*>(p + i + 2);
      return n;
    }
    i += 2 + n;
  }
  return 0;
}

const char* reasonText(uint16_t r) {
  switch (r) {
    case 1: return "Unspecified";
    case 2: return "Auth no longer valid";
    case 3: return "Leaving network";
    case 4: return "Inactivity";
    case 5: return "AP at capacity";
    case 6: return "Frame before auth";
    case 7: return "Not associated";
    case 8: return "Station left";
    case 15: return "Handshake timeout";
    default: return "Other";
  }
}

}  // namespace core
