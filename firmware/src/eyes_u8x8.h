#pragma once

// A U8g2 "display" for the round-eyes build: it looks like a 128x64 screen to U8g2, so the face, home screen, games
// and drawings draw exactly as before, but it touches no pins. Each finished frame (U8g2's sendBuffer ends in a
// REFRESH) and the contrast and power-save calls go to the hooks below, which the eye presenter sets.

#include <Arduino.h>

#include "config.h"

#if DISPLAY_ROUND_EYES

#include <U8g2lib.h>

struct EyesDisplayHooks {
  void (*frame)(const uint8_t* buf) = nullptr;   // 1024 bytes: 8 pages x 128 columns, a byte = 8 pixels down
  void (*contrast)(uint8_t level) = nullptr;     // 0-255
  void (*power)(bool on) = nullptr;
};
extern EyesDisplayHooks eyesDisplayHooks;

uint8_t eyesDisplayCb(u8x8_t* u8x8, uint8_t msg, uint8_t arg, void* ptr);

class U8G2_EYES : public U8G2 {
 public:
  explicit U8G2_EYES(const u8g2_cb_t* rotation) : U8G2() {
    u8g2_SetupDisplay(&u8g2, eyesDisplayCb, u8x8_cad_empty, u8x8_byte_empty, u8x8_dummy_cb);
    u8g2_SetupBuffer(&u8g2, buf_, 8, u8g2_ll_hvline_vertical_top_lsb, rotation);
  }

 private:
  uint8_t buf_[128 * 8];
};

#endif  // DISPLAY_ROUND_EYES
