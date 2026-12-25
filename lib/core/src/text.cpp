#include "text.h"

#include <stdint.h>
#include <string.h>

namespace core {

static bool inFont(uint32_t c) {
  if ((c >= 0x20 && c <= 0x7E) || (c >= 0xC0 && c <= 0xFF)) return true;
  static const uint16_t extra[] = {0x11E, 0x11F, 0x130, 0x131, 0x15E, 0x15F};
  for (uint16_t e : extra)
    if (c == e) return true;
  return false;
}

void sanitize(const char* in, size_t len, char* out, size_t outSize) {
  if (!outSize) return;
  size_t w = 0, i = 0;
  while (i < len && in[i]) {
    const uint8_t c = in[i];
    size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
    uint32_t cp = n == 1 ? c : n ? c & (0x7F >> n) : 0;
    bool ok = n && i + n <= len;
    for (size_t k = 1; ok && k < n; k++) {
      if ((in[i + k] & 0xC0) != 0x80) ok = false;
      cp = (cp << 6) | (in[i + k] & 0x3F);
    }
    if (!ok) n = 1;
    if (ok && inFont(cp)) {
      if (w + n >= outSize) break;
      memcpy(out + w, in + i, n);
      w += n;
    } else {
      if (w + 1 >= outSize) break;
      out[w++] = '?';
    }
    i += n;
  }
  out[w] = 0;
}

void csvCell(const char* in, char* out, size_t outSize) {
  if (outSize < 4) {
    if (outSize) out[0] = 0;
    return;
  }
  size_t w = 0;
  out[w++] = '"';
  if (*in && strchr("=+-@\t\r", *in)) out[w++] = '\'';
  for (; *in; in++) {
    const size_t need = *in == '"' ? 2 : 1;
    if (w + need + 2 > outSize) break;
    if (*in == '"') out[w++] = '"';
    out[w++] = *in;
  }
  out[w++] = '"';
  out[w] = 0;
}

int batteryPercent(int mv) {
  static const struct { int mv, pct; } curve[] = {{3300, 0},  {3600, 10}, {3700, 25}, {3750, 40}, {3800, 52},
                                                  {3900, 68}, {4000, 82}, {4100, 94}, {4180, 100}};
  const int n = sizeof(curve) / sizeof(curve[0]);
  if (mv <= curve[0].mv) return 0;
  for (int i = 1; i < n; i++)
    if (mv < curve[i].mv)
      return curve[i - 1].pct + (curve[i].pct - curve[i - 1].pct) * (mv - curve[i - 1].mv) / (curve[i].mv - curve[i - 1].mv);
  return 100;
}

}  // namespace core
