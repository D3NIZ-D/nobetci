#pragma once
#include <LovyanGFX.hpp>

namespace display {
bool begin();                   // display + canvas; false means out of memory
LGFX_Sprite& canvas();
void show();                    // pushes the canvas to the display
void setBrightness(int pct);
bool touch(int& x, int& y);     // true while pressed
void calibrate(uint16_t out[8]);
void applyCalibration(uint16_t cal[8]);
const char* panelName();
}  // namespace display
