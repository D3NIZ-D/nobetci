#define LGFX_AUTODETECT
#include <LovyanGFX.hpp>

#include "display.h"
#include "screens.h"

// Boards ship with either an ILI9341 or an ST7789 panel. The library detects it at boot;
// if the panel ID cannot be read, the fixed ILI9341 configuration below is used.
namespace {

class ManualCyd : public lgfx::LGFX_Device {
  lgfx::Panel_ILI9341 panel_;
  lgfx::Bus_SPI bus_;
  lgfx::Light_PWM light_;
  lgfx::Touch_XPT2046 touch_;

 public:
  ManualCyd() {
    auto b = bus_.config();
    b.spi_host = HSPI_HOST;
    b.freq_write = 40000000;
    b.freq_read = 16000000;
    b.pin_sclk = 14; b.pin_mosi = 13; b.pin_miso = 12; b.pin_dc = 2;
    bus_.config(b);
    panel_.setBus(&bus_);
    auto p = panel_.config();
    p.pin_cs = 15;
    p.pin_rst = p.pin_busy = -1;
    p.offset_rotation = 2;
    p.bus_shared = false;
    panel_.config(p);
    auto l = light_.config();
    l.pin_bl = 21;
    l.pwm_channel = 7;
    light_.config(l);
    panel_.setLight(&light_);
    auto t = touch_.config();
    t.x_min = 300; t.x_max = 3900; t.y_min = 3700; t.y_max = 200;
    t.pin_int = -1;
    t.bus_shared = false;
    t.spi_host = -1;  // both SPI buses are taken by the display and SD; touch is bit-banged
    t.pin_sclk = 25; t.pin_mosi = 32; t.pin_miso = 39; t.pin_cs = 33;
    touch_.config(t);
    panel_.setTouch(&touch_);
    setPanel(&panel_);
  }
};

LGFX autoLcd;
lgfx::LGFX_Device* lcd = &autoLcd;
LGFX_Sprite* spr = nullptr;
const char* name = "?";

}  // namespace

namespace display {

bool begin() {
  autoLcd.init();
  if (autoLcd.getBoard() == lgfx::board_t::board_Sunton_ESP32_2432S028) {
    // The library sets this rotation offset only for the ILI9341 variant (name shown on the About screen).
    name = autoLcd.panel()->config().offset_rotation == 2 ? "ILI9341" : "ST7789";
  } else {
    lcd = new ManualCyd();
    lcd->init();
    name = "ILI9341 (fixed)";
  }
  lcd->setRotation(1);
  lcd->fillScreen(0);
  spr = new LGFX_Sprite(lcd);
  return ui::prepareCanvas(*spr);
}

LGFX_Sprite& canvas() { return *spr; }
void show() { spr->pushSprite(0, 0); }

void setBrightness(int pct) { lcd->setBrightness(pct * 255 / 100); }

bool touch(int& x, int& y) {
  int32_t tx, ty;
  if (!lcd->getTouch(&tx, &ty)) return false;
  x = tx;
  y = ty;
  return true;
}

void calibrate(uint16_t out[8]) {
  lcd->fillScreen(0);
  lcd->setTextColor(0xFFFFFFu);
  lcd->setTextDatum(textdatum_t::middle_center);
  lcd->drawString("Touch the corners marked by the arrows", lcd->width() / 2, lcd->height() / 2);
  lcd->calibrateTouch(out, 0xFFB938u, 0x000000u, 24);
}

void applyCalibration(uint16_t cal[8]) { lcd->setTouchCalibrate(cal); }

const char* panelName() { return name; }

}  // namespace display
