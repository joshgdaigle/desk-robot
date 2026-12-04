#include "eyes.h"

#if DISPLAY_ROUND_EYES

#include "eyes_u8x8.h"

Eyes eyes;

static const int CHUNK_ROWS = 12;   // panel rows per DMA push (5.6 KB)

// A source pixel of U8g2's buffer: 8 pages of 128 columns, a byte = 8 pixels down, bit 0 on top.
static inline bool srcPixel(const uint8_t* buf, int x, int y) { return (buf[(y >> 3) * 128 + x] >> (y & 7)) & 1; }

static uint16_t scaled(uint32_t rgb, uint8_t bright) {
  return gc9a01Color(((rgb >> 16) & 0xFF) * bright / 255, ((rgb >> 8) & 0xFF) * bright / 255,
                     (rgb & 0xFF) * bright / 255);
}

void Eyes::begin(Gc9a01& bus, Face& face, HomeScreen& home) {
  bus_ = &bus;
  face_ = &face;
  home_ = &home;
  homeOk_ = homeArt_.begin();
  if (!homeOk_) Serial.println("[eyes] no PSRAM for the home canvases; the home screen is drawn like One");
  face.setMouth(false);   // the head has a printed mouth; on screen it would show inside both eye windows
  for (auto& l : line_) l = static_cast<uint16_t*>(heap_caps_malloc(N * CHUNK_ROWS * 2, MALLOC_CAP_DMA));
  recolour();
  layoutMaps();
  eyesDisplayHooks.frame = [](const uint8_t* buf) { eyes.frame(buf); };
  eyesDisplayHooks.contrast = [](uint8_t level) { eyes.setBrightness(level); };
  eyesDisplayHooks.power = [](bool on) { eyes.setPower(on); };
}

void Eyes::recolour() {
  onColour_ = scaled(EYE_COLOUR_ON, bright_);
  offColour_ = scaled(EYE_COLOUR_OFF, bright_);
  for (auto& s : st_) s.whole = true;
}

void Eyes::setLayout(EyeLayout l) {
  if (l == layout_) return;
  layout_ = l;
  layoutMaps();
}

void Eyes::setBrightness(uint8_t level) {
  if (level == bright_) return;
  bright_ = level;
  recolour();   // every pixel's colour changes: send everything, or the eyes come out striped
}

void Eyes::setPower(bool on) {
  if (on == on_ || bus_ == nullptr) return;
  on_ = on;
  for (int p = 0; p < Gc9a01::PANELS; ++p) bus_->power(p, on);
  if (on) for (auto& s : st_) s.whole = true;
}

// Which source pixel each panel pixel shows, for the current layout.
void Eyes::layoutMaps() {
  const Face::EyeFrame& f = face_->eyeFrame();
  lastRestLx_ = f.restLx;
  lastRestRx_ = f.restRx;
  lastRestY_ = f.restY;
  for (int e = 0; e < Gc9a01::PANELS; ++e) {
    EyeMap& m = map_[e];
    EyeState& s = st_[e];
    s.whole = true;
    s.lid = false;
    m.maskFrom = 128;
    m.maskTo = -1;
    if (layout_ == EyeLayout::Face) {
      // A (240 / scale)-pixel window centred on the eye's resting place, scaled up whole-pixel.
      const int win = N / EYE_SCALE;
      int cx = static_cast<int>(lroundf(e == 0 ? f.restLx : f.restRx));
      int cy = static_cast<int>(lroundf(f.restY));
      m.srcX0 = cx - win / 2;
      m.srcW = win;
      int y0 = cy - win / 2;
      for (int i = 0; i < N; ++i) {
        int sx = m.srcX0 + i / EYE_SCALE;
        m.col[i] = (sx >= 0 && sx < 128) ? i / EYE_SCALE : -1;
        int sy = y0 + i / EYE_SCALE;
        m.row[i] = (sy >= 0 && sy < 64) ? sy : -1;
      }
    } else if (e == 0) {
      // The whole 128x64 at 1.75x (224x112), centred. Its corners reach ~5 px past the round edge.
      m.srcX0 = 0;
      m.srcW = 128;
      for (int i = 0; i < N; ++i) {
        int x = i - (N - 224) / 2, y = i - (N - 112) / 2;
        m.col[i] = (x >= 0 && x < 224) ? x * 4 / 7 : -1;
        m.row[i] = (y >= 0 && y < 112) ? y * 4 / 7 : -1;
      }
    } else {
      s.lid = true;   // the other eye "concentrates": a closed lid
    }
  }
}

// One source row as the eye sees it: bit i = source column srcX0 + i, blanked past the line between the eyes.
void Eyes::sourceRow(const uint8_t* buf, int e, int y, uint8_t* out) const {
  const EyeMap& m = map_[e];
  memset(out, 0, MAX_SRC_W / 8);
  for (int i = 0; i < m.srcW; ++i) {
    int sx = m.srcX0 + i;
    if (sx < 0 || sx >= 128 || (sx >= m.maskFrom && sx <= m.maskTo)) continue;
    if (srcPixel(buf, sx, y)) out[i >> 3] |= 1 << (i & 7);
  }
}

bool Eyes::nativeHome() const {
  if (layout_ != EyeLayout::Home || !homeOk_ || home_ == nullptr) return false;
  IdleMode idle = home_->settings().idle;
  return idle == IdleMode::Clock || idle == IdleMode::Roam;
}

void Eyes::frame(const uint8_t* buf) {
  if (bus_ == nullptr || !bus_->ok() || !on_) return;
  bool native = nativeHome();
  if (native != wasNative_) {   // switching between drawn and mapped: everything goes out again
    wasNative_ = native;
    for (auto& s : st_) s.whole = true;
  }
  if (native) {
    drawHome();
    return;
  }
  if (layout_ == EyeLayout::Face) {
    const Face::EyeFrame& f = face_->eyeFrame();
    // A new face pack moves the eyes' resting places: new windows.
    if (f.restLx != lastRestLx_ || f.restRx != lastRestRx_ || f.restY != lastRestY_) layoutMaps();
    if (!f.cyclops) {
      int mid = static_cast<int>(floorf(f.mid));
      map_[0].maskFrom = mid;           // left eye: nothing right of the line
      map_[0].maskTo = 127;
      map_[1].maskFrom = 0;             // right eye: nothing left of it
      map_[1].maskTo = mid - 1;
    }
  }
  static uint8_t fresh[64][MAX_SRC_W / 8];
  for (int e = 0; e < Gc9a01::PANELS; ++e) {
    EyeState& s = st_[e];
    if (s.lid) {
      if (s.whole) drawLid(e);
      s.whole = false;
      continue;
    }
    bool changed[64];
    for (int y = 0; y < 64; ++y) {
      sourceRow(buf, e, y, fresh[y]);
      changed[y] = s.whole || memcmp(fresh[y], s.rows[y], sizeof(fresh[y])) != 0;
    }
    // Runs of panel rows whose source row changed (everything when whole).
    const EyeMap& m = map_[e];
    int runStart = -1;
    for (int y = 0; y <= N; ++y) {
      bool dirty = y < N && (s.whole || (m.row[y] >= 0 && changed[m.row[y]]));
      if (dirty && runStart < 0) runStart = y;
      if (!dirty && runStart >= 0) {
        sendRows(e, runStart, y - 1, fresh);
        runStart = -1;
      }
    }
    memcpy(s.rows, fresh, sizeof(fresh));
    s.whole = false;
  }
  bus_->wait();   // the line buffers are reused next frame
}

void Eyes::sendRows(int e, int y0, int y1, const uint8_t (*rows)[MAX_SRC_W / 8]) {
  const EyeMap& m = map_[e];
  bus_->window(e, 0, y0, N - 1, y1);
  for (int y = y0; y <= y1; y += CHUNK_ROWS) {
    int n = min(CHUNK_ROWS, y1 - y + 1);
    bus_->waitPending(e, 1);   // the buffer about to be filled went out two pushes ago
    uint16_t* out = line_[lineNext_];
    lineNext_ ^= 1;
    for (int r = 0; r < n; ++r) {
      int sr = m.row[y + r];
      uint16_t* px = out + r * N;
      if (sr < 0) {
        for (int x = 0; x < N; ++x) px[x] = offColour_;
        continue;
      }
      const uint8_t* bits = rows[sr];
      for (int x = 0; x < N; ++x) {
        int c = m.col[x];
        px[x] = (c >= 0 && ((bits[c >> 3] >> (c & 7)) & 1)) ? onColour_ : offColour_;
      }
    }
    bus_->push(e, out, n * N);
  }
}

// The native home screen: render (only what changed, or all after a colour, brightness or layout change), then send.
void Eyes::drawHome() {
  auto scale = [&](uint32_t rgb, int pct) {
    uint32_t k = bright_ * pct / 100;
    return (((rgb >> 16) & 0xFF) * k / 255) << 16 | (((rgb >> 8) & 0xFF) * k / 255) << 8 | ((rgb & 0xFF) * k / 255);
  };
  bool force = st_[0].whole || st_[1].whole;
  uint8_t redrawn = homeArt_.render(*home_, scale(EYE_COLOUR_ON, 100), scale(EYE_COLOUR_ON, 45),
                                    scale(EYE_COLOUR_OFF, 100), force);
  for (int e = 0; e < Gc9a01::PANELS; ++e) {
    if (redrawn & (1 << e)) sendCanvas(e, homeArt_.pixels(e));
    st_[e].whole = false;
  }
  bus_->wait();
}

// A whole 240x240 canvas (in PSRAM) out through the DMA line buffers.
void Eyes::sendCanvas(int e, const uint16_t* px) {
  bus_->window(e, 0, 0, N - 1, N - 1);
  for (int y = 0; y < N; y += CHUNK_ROWS) {
    int n = min(CHUNK_ROWS, N - y);
    bus_->waitPending(e, 1);
    uint16_t* out = line_[lineNext_];
    lineNext_ ^= 1;
    memcpy(out, px + y * N, n * N * 2);
    bus_->push(e, out, n * N);
  }
}

// A closed lid: a short bar across the middle.
void Eyes::drawLid(int e) {
  bus_->fill(e, offColour_);
  const int w = 140, h = 14;
  uint16_t* out = line_[0];
  for (int i = 0; i < w * h; ++i) out[i] = onColour_;
  bus_->window(e, (N - w) / 2, (N - h) / 2, (N + w) / 2 - 1, (N + h) / 2 - 1);
  bus_->push(e, out, w * h);
  bus_->wait();
}

#endif  // DISPLAY_ROUND_EYES
