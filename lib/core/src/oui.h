// Camera vendor / low-cost IoT Wi-Fi module lookup (first 3 bytes of the MAC address).
#pragma once
#include "frames.h"

namespace core {

enum class OuiClass : uint8_t { None, Camera, Module };

struct OuiMatch {
  OuiClass cls;
  const char* vendor;
};
OuiMatch lookupOui(const Mac& m);

}  // namespace core
