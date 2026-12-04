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
  // Colours are 0xRRGGBB, already scaled for brightness.
  uint8_t render(HomeScreen& home, uint32_t on, uint32_t dim, uint32_t off, bool force);
  // A canvas's pixels: 240 x 240 RGB565, high byte first (as the panels want them).
  const uint16_t* pixels(int eye) const;

 private:
  void drawClock(const HomeSettings& s, bool haveTime, const struct tm& t, uint32_t on, uint32_t dim, uint32_t off);
  void drawWeather(const HomeSettings& s, const HomeScreen::Weather& w, bool haveTime, const struct tm& t,
                   uint32_t on, uint32_t dim, uint32_t off);
  void drawIcon(int code, bool day, int cx, int cy, uint32_t on, uint32_t off);

  int lastSecond_ = -1;
  char lastWeather_[96] = "";
  bool ok_ = false;
};

#endif  // DISPLAY_ROUND_EYES
