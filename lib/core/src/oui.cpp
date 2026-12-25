#include "oui.h"

#include "oui_table.h"

namespace core {

OuiMatch lookupOui(const Mac& m) {
  if (m.isLocal() || m.isMulticast()) return {OuiClass::None, nullptr};
  const uint32_t key = (uint32_t(m.b[0]) << 16) | (uint32_t(m.b[1]) << 8) | m.b[2];
  int lo = 0, hi = OUI_COUNT - 1;
  while (lo <= hi) {
    const int mid = (lo + hi) / 2;
    const uint32_t v = OUI_TABLE[mid] >> 8;
    if (v == key) {
      const uint8_t vendor = OUI_TABLE[mid] & 0xFF;
      return {vendor < OUI_CAMERA_VENDORS ? OuiClass::Camera : OuiClass::Module, OUI_VENDORS[vendor]};
    }
    if (v < key) lo = mid + 1; else hi = mid - 1;
  }
  return {OuiClass::None, nullptr};
}

}  // namespace core
