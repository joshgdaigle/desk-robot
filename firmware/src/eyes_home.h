#pragma once

// The home screen on the round eyes: an analog clock in the left eye and the weather in the right, drawn in colour
// on two 240x240 canvases (LovyanGFX sprites in PSRAM). HomeScreen still keeps the time, fetches the weather and
// runs the night schedule; this only draws. docs/eyes/architecture.md, "Home renderer".

#include <Arduino.h>

#include "config.h"

#if DISPLAY_ROUND_EYES

#include "home_screen.h"

class EyesHome {
 public:
  bool begin();
  // Redraws the canvases whose content changed (or both if `force`). Bit 0 = left (clock) redrawn, bit 1 = right.
  // The home screen has its own palette (blue rim, gold hands, weather in colour), scaled here by `bright` (0-255);
  // `off` is the background, 0xRRGGBB, already scaled.
  uint8_t render(HomeScreen& home, uint8_t bright, uint32_t off, bool force);
  // A canvas's pixels: 240 x 240 RGB565, high byte first (as the panels want them).
  const uint16_t* pixels(int eye) const;

 private:
  void drawClock(const HomeSettings& s, bool haveTime, const struct tm& t, uint32_t off);
  void drawWeather(const HomeSettings& s, const HomeScreen::Weather& w, bool haveTime, const struct tm& t,
                   uint32_t off);
  void drawIcon(int code, bool day, int cx, int cy, uint32_t off);
  uint32_t col(uint32_t rgb) const;   // a palette colour at the current brightness

  uint8_t bright_ = 255;

  int lastSecond_ = -1;
  char lastWeather_[96] = "";
  bool ok_ = false;
};

#endif  // DISPLAY_ROUND_EYES
