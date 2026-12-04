#pragma once

// The eye presenter: turns each 128x64 1-bit frame (the face, games, drawings) into two round 240x240 colour eyes.
// docs/eyes/architecture.md, "Eye presenter".
//
//   Face  each eye shows a window around that eye's resting place, scaled EYE_SCALE x; nothing past the line
//         between the eyes, so the other eye never shows
//   One   the whole 128x64 in the left eye at 1.75x; the right eye shows a closed lid
//   Home  the home screen: with the clock idle screen, an analog clock in the left eye and the weather in the
//         right, drawn natively in colour (eyes_home); with a game, drawn like One
//
// Colour: lit pixels glow, a warm centre shading to a deeper edge colour with the distance from the middle of the
// lens, in a pair of colours picked by the emotion (gold when happy, blue when sad...), faded over ~250 ms when it
// changes. A blue rim rings each lens, as on the home screen. One lookup table by distance from the centre does it.
//
// Only rows that changed since the last frame are sent. Everything is sent whole after a layout, colour,
// brightness or power change.

#include <Arduino.h>

#include "config.h"

#if DISPLAY_ROUND_EYES

#include "face.h"
#include "gc9a01.h"
#include "eyes_home.h"

enum class EyeLayout : uint8_t { Face, One, Home };

class Eyes {
 public:
  void begin(Gc9a01& bus, Face& face, HomeScreen& home);
  void setLayout(EyeLayout l);
  EyeLayout layout() const { return layout_; }

  // From the virtual display (eyes_u8x8): a finished frame, U8g2's page layout.
  void frame(const uint8_t* buf);
  void setBrightness(uint8_t level);   // 0-255
  void setPower(bool on);

 private:
  static const int N = Gc9a01::W;      // 240: panels are square
  static const int MAX_SRC_W = 128;    // bits per source row we keep
  struct EyeMap {
    int16_t col[N];                    // panel column -> source column index in the row bits, -1 = background
    int16_t row[N];                    // panel row -> source row (0..63), -1 = background
    int srcX0 = 0, srcW = 0;           // which source columns a row's bits hold
    int maskFrom = 128, maskTo = -1;   // source columns blanked this frame (past the line between the eyes)
  };
  struct EyeState {
    uint8_t rows[64][MAX_SRC_W / 8];   // last sent source rows (masked), bit i = column srcX0 + i
    bool whole = true;                 // send everything next frame
    bool lid = false;                  // this eye shows the closed lid (layout One, right eye)
  };

  void layoutMaps();
  void sourceRow(const uint8_t* buf, int eye, int y, uint8_t* out) const;
  void sendRows(int eye, int y0, int y1, const uint8_t (*rows)[MAX_SRC_W / 8]);
  void drawLid(int eye);
  void recolour();
  void moodColour(uint32_t nowMs);
  uint16_t litAt(int x, int y) const { return litLut_[(sq_[x] + sq_[y]) >> LUT_SHIFT]; }
  uint16_t offAt(int x, int y) const { return offLut_[(sq_[x] + sq_[y]) >> LUT_SHIFT]; }
  bool nativeHome() const;
  void drawHome();
  void sendCanvas(int eye, const uint16_t* px);

  Gc9a01* bus_ = nullptr;
  Face* face_ = nullptr;
  HomeScreen* home_ = nullptr;
  EyesHome homeArt_;
  bool homeOk_ = false;
  bool wasNative_ = false;
  EyeLayout layout_ = EyeLayout::Face;
  EyeMap map_[Gc9a01::PANELS];
  EyeState st_[Gc9a01::PANELS];
  float lastRestLx_ = -1, lastRestRx_ = -1, lastRestY_ = -1;
  uint8_t bright_ = 255;
  bool on_ = true;
  uint16_t offColour_ = 0;                  // wire order, after brightness
  // Colour by distance from the lens centre: index = (dx^2 + dy^2) >> LUT_SHIFT. Wire order, after brightness.
  static const int LUT_SHIFT = 5;
  static const int LUT_N = (2 * (N / 2) * (N / 2) >> LUT_SHIFT) + 1;
  uint16_t sq_[N];                          // (i - centre)^2
  uint16_t litLut_[LUT_N], offLut_[LUT_N];
  struct Glow { uint32_t centre, edge; };
  Glow glowFrom_ = {0, 0}, glowTo_ = {0, 0}, glowNow_ = {0, 0};
  uint32_t glowSinceMs_ = 0;
  bool glowFading_ = false;
  int glowFor_ = -1;                        // the emotion (or -2 asleep) glowTo_ is for
  uint16_t* line_[2] = {nullptr, nullptr};  // DMA line buffers
  int lineNext_ = 0;
};

extern Eyes eyes;

#endif  // DISPLAY_ROUND_EYES
