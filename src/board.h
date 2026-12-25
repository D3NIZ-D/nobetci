// ESP32-2432S028R (CYD) pin map. LovyanGFX already knows the display and touch pins.
#pragma once
#include <stdint.h>

namespace board {
constexpr int SD_SCK = 18, SD_MISO = 19, SD_MOSI = 23, SD_CS = 5;
constexpr int LED_R = 4, LED_G = 16, LED_B = 17;  // LOW = on
constexpr int BTN_BOOT = 0;
constexpr int BAT_ADC = 35;  // P3 connector, midpoint of the 100K/100K divider
}  // namespace board

constexpr const char* NOBETCI_VERSION = "0.3.0";
