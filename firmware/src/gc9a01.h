#pragma once

// Two GC9A01 round 240x240 panels (the eyes) on one SPI bus: shared SCK, MOSI, DC and reset, a chip select each.
// ESP-IDF spi_master with DMA. Pixels are RGB565, sent high byte first (use gc9a01Color() to make one).
// docs/eyes/architecture.md has the why: 80 MHz is the only SPI clock whose harmonics miss WiFi channels 1, 6, 11.

#include <Arduino.h>

#include "config.h"

#if DISPLAY_ROUND_EYES

#include <driver/spi_master.h>

// RGB565 in wire byte order (high byte first), from 8-bit r, g, b.
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}
constexpr uint16_t gc9a01Color(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(rgb565(r, g, b) >> 8 | (rgb565(r, g, b) & 0xFF) << 8);
}

class Gc9a01 {
 public:
  static const int W = 240, H = 240;
  static const int PANELS = 2;   // 0 = left eye, 1 = right eye

  // Starts the bus and both panels. False if the SPI bus couldn't start.
  bool begin(int sck, int mosi, int dc, int csLeft, int csRight, int hz);
  bool ok() const { return ok_; }

  // Pixels go to the rectangle x0..x1, y0..y1 (inclusive), filled left to right, top to bottom.
  void window(int panel, int x0, int y0, int x1, int y1);
  // Queue n pixels for the last window (DMA). `px` must be in internal DMA memory and stay untouched until wait().
  void push(int panel, const uint16_t* px, size_t n);
  // Wait for every queued push to finish.
  void wait();
  // Wait until at most `n` pushes are still queued on this panel (to reuse a buffer that was sent n pushes ago).
  void waitPending(int panel, int n);
  // A whole panel in one colour.
  void fill(int panel, uint16_t color);
  // Display off (black, backlight still on: these modules have no backlight pin) and sleep, or back on.
  void power(int panel, bool on);

 private:
  void command(int panel, uint8_t cmd, const uint8_t* data = nullptr, size_t n = 0);
  void initPanel(int panel);

  spi_device_handle_t dev_[PANELS] = {};
  int dc_ = -1;
  int pending_[PANELS] = {};
  bool ok_ = false;
};

#endif  // DISPLAY_ROUND_EYES
