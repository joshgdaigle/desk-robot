#include "eyes_home.h"

#if DISPLAY_ROUND_EYES

#include <LovyanGFX.hpp>
#include <WiFi.h>

static LGFX_Sprite canvas[2];   // 0 = left eye (clock), 1 = right eye (weather)
static const int C = 120;       // centre of a 240x240 eye

// The home screen's palette, 0xRRGGBB at full brightness.
static const uint32_t RIM = 0x1E78FF;        // the blue ring round both eyes
static const uint32_t HANDS = 0xFFB400;      // gold
static const uint32_t MARKS = 0xFFFFFF;      // hour bars
static const uint32_t TICKS = 0x707070;      // minute dots
static const uint32_t DATE = 0xB4B4B4;       // light grey: the date, small text
static const uint32_t TEMP = 0xFFFFFF;       // the temperature, the calendar's day
static const uint32_t SUN = 0xFFD200;
static const uint32_t MOON = 0xF0E6B4;       // pale cream
static const uint32_t CLOUD = 0x9A9A9A;
static const uint32_t RAIN = 0x3C8CFF;
static const uint32_t SNOW = 0xFFFFFF;
static const uint32_t BOLT = 0xFFD200;
static const uint32_t FOG = 0x8C8C8C;

static const char* const WEEKDAYS[] = {"Sun", "Mon", "Tue", "Wed", "Thu", "Fri", "Sat"};
static const char* const MONTHS[] = {"Jan", "Feb", "Mar", "Apr", "May", "Jun",
                                     "Jul", "Aug", "Sep", "Oct", "Nov", "Dec"};

bool EyesHome::begin() {
  for (auto& c : canvas) {
    c.setPsram(true);
    c.setColorDepth(16);
    if (c.createSprite(240, 240) == nullptr) return false;
  }
  ok_ = true;
  return true;
}

const uint16_t* EyesHome::pixels(int eye) const { return static_cast<const uint16_t*>(canvas[eye].getBuffer()); }

// A point `r` px from the centre at clock angle `deg` (0 = 12 o'clock, clockwise).
static void polar(float deg, float r, int& x, int& y) {
  float a = deg * static_cast<float>(M_PI) / 180.0f;
  x = C + static_cast<int>(lroundf(r * sinf(a)));
  y = C - static_cast<int>(lroundf(r * cosf(a)));
}

uint32_t EyesHome::col(uint32_t rgb) const {
  uint32_t k = bright_;
  return (((rgb >> 16) & 0xFF) * k / 255) << 16 | (((rgb >> 8) & 0xFF) * k / 255) << 8 | ((rgb & 0xFF) * k / 255);
}

uint8_t EyesHome::render(HomeScreen& home, uint8_t bright, uint32_t off, bool force) {
  if (!ok_) return 0;
  bright_ = bright;
  const HomeSettings s = home.settings();
  HomeScreen::Weather w = home.weatherNow();
  struct tm t = {};
  bool haveTime = getLocalTime(&t, 0);

  uint8_t redrawn = 0;
  int second = haveTime ? t.tm_hour * 3600 + t.tm_min * 60 + t.tm_sec : -2;
  if (force || second != lastSecond_) {
    drawClock(s, haveTime, t, off);
    lastSecond_ = second;
    redrawn |= 1;
  }
  // The weather eye changes only with the weather, its settings, the date (shown when the weather is off) or brightness.
  char sig[sizeof(lastWeather_)];
  snprintf(sig, sizeof(sig), "%d%d%d|%d|%d|%d|%d|%d|%c%d|%s|%s|%d|%d|%d|%06lx", s.weather, w.valid, w.error[0] != 0,
           static_cast<int>(lroundf(w.temp)), static_cast<int>(lroundf(w.hi)), static_cast<int>(lroundf(w.lo)),
           w.code, w.day, s.unit, s.sun, w.sunrise, w.sunset, s.h24, haveTime ? t.tm_yday : -1,
           bright, static_cast<unsigned long>(off));
  if (force || strcmp(sig, lastWeather_) != 0) {
    drawWeather(s, w, haveTime, t, off);
    strlcpy(lastWeather_, sig, sizeof(lastWeather_));
    redrawn |= 2;
  }
  return redrawn;
}

void EyesHome::drawClock(const HomeSettings& s, bool haveTime, const struct tm& t, uint32_t off) {
  LGFX_Sprite& c = canvas[0];
  const uint32_t hands = col(HANDS);
  c.fillScreen(off);
  // blue rim, then the 60 marks: bars at the hours (longer at 12, 3, 6, 9), dots between
  c.fillSmoothCircle(C, C, 117, col(RIM));
  c.fillSmoothCircle(C, C, 111, off);
  for (int i = 0; i < 60; ++i) {
    int x0, y0, x1, y1;
    if (i % 5 == 0) {
      bool quarter = i % 15 == 0;
      polar(i * 6.0f, quarter ? 84 : 92, x0, y0);
      polar(i * 6.0f, 104, x1, y1);
      c.drawWideLine(x0, y0, x1, y1, quarter ? 3.5f : 2.5f, col(MARKS));
    } else {
      polar(i * 6.0f, 102, x0, y0);
      c.fillSmoothCircle(x0, y0, 2, col(TICKS));
    }
  }
  c.setTextDatum(textdatum_t::middle_center);
  c.setTextColor(col(DATE));
  c.setFont(&fonts::FreeSansBold9pt7b);
  if (!haveTime) {
    c.drawString(WiFi.status() == WL_CONNECTED ? "setting the clock" : "waiting for WiFi", C, C + 40);
    return;
  }
  // the date under the centre, under the hands
  char buf[32];
  if (s.weekday) {
    if (s.dmy) snprintf(buf, sizeof(buf), "%s %d %s", WEEKDAYS[t.tm_wday], t.tm_mday, MONTHS[t.tm_mon]);
    else snprintf(buf, sizeof(buf), "%s %s %d", WEEKDAYS[t.tm_wday], MONTHS[t.tm_mon], t.tm_mday);
  } else {
    if (s.dmy) snprintf(buf, sizeof(buf), "%d %s", t.tm_mday, MONTHS[t.tm_mon]);
    else snprintf(buf, sizeof(buf), "%s %d", MONTHS[t.tm_mon], t.tm_mday);
  }
  c.drawString(buf, C, C + 46);

  float sec = t.tm_sec, min = t.tm_min + sec / 60.0f, hr = (t.tm_hour % 12) + min / 60.0f;
  int x, y, xb, yb;
  polar(hr * 30.0f, 58, x, y);
  c.drawWedgeLine(C, C, x, y, 6.0f, 2.5f, hands);   // hour
  polar(min * 6.0f, 90, x, y);
  c.drawWedgeLine(C, C, x, y, 4.5f, 1.5f, hands);   // minute
  polar(sec * 6.0f, 98, x, y);
  polar(sec * 6.0f + 180.0f, 20, xb, yb);
  c.drawWideLine(xb, yb, x, y, 1.0f, hands);        // second, with a short tail
  c.fillSmoothCircle(C, C, 8, hands);
  c.fillSmoothCircle(C, C, 3, off);
}

// Weather icon, about 90 px across, centred on cx, cy. WMO codes (Open-Meteo), grouped as the OLED's icons are.
void EyesHome::drawIcon(int code, bool day, int cx, int cy, uint32_t off) {
  LGFX_Sprite& c = canvas[1];
  const uint32_t sunC = col(SUN), moonC = col(MOON), cloudC = col(CLOUD);
  auto sun = [&](int x, int y, int r) {
    c.fillSmoothCircle(x, y, r, sunC);
    for (int i = 0; i < 8; ++i) {
      int x0, y0, x1, y1;
      float a = i * 45.0f * static_cast<float>(M_PI) / 180.0f;
      x0 = x + static_cast<int>(lroundf((r + 7) * sinf(a)));
      y0 = y - static_cast<int>(lroundf((r + 7) * cosf(a)));
      x1 = x + static_cast<int>(lroundf((r + 16) * sinf(a)));
      y1 = y - static_cast<int>(lroundf((r + 16) * cosf(a)));
      c.drawWideLine(x0, y0, x1, y1, 2.5f, sunC);
    }
  };
  auto moon = [&](int x, int y, int r) {
    c.fillSmoothCircle(x, y, r, moonC);
    c.fillSmoothCircle(x + r * 2 / 3, y - r / 3, r - 2, off);
  };
  auto cloud = [&](int x, int y) {   // x, y: middle of its flat bottom
    c.fillSmoothCircle(x - 22, y - 14, 14, cloudC);
    c.fillSmoothCircle(x + 2, y - 24, 22, cloudC);
    c.fillSmoothCircle(x + 26, y - 13, 13, cloudC);
    c.fillSmoothRoundRect(x - 36, y - 20, 75, 20, 8, cloudC);
  };
  auto drop = [&](int x, int y) {   // a raindrop, x, y: the middle of its round bottom
    c.fillSmoothCircle(x, y, 4, col(RAIN));
    c.fillTriangle(x - 4, y - 1, x + 4, y - 1, x, y - 11, col(RAIN));
  };
  if (code == 0) {                                               // clear
    if (day) sun(cx, cy, 22);
    else moon(cx, cy, 30);
  } else if (code == 1 || code == 2) {                           // partly cloudy
    if (day) sun(cx - 16, cy - 14, 16);
    else moon(cx - 14, cy - 14, 22);
    c.fillSmoothRoundRect(cx - 34, cy - 2, 90, 40, 18, off);     // a gap so the cloud stands out
    cloud(cx + 10, cy + 30);
  } else if (code == 3) {                                        // overcast
    cloud(cx, cy + 20);
  } else if (code == 45 || code == 48) {                         // fog
    for (int i = 0; i < 4; ++i) c.drawWideLine(cx - 38 + (i % 2) * 8, cy - 24 + i * 16, cx + 38 - (i % 2) * 8,
                                               cy - 24 + i * 16, 3.0f, col(FOG));
  } else if ((code >= 71 && code <= 77) || code == 85 || code == 86) {   // snow
    cloud(cx, cy + 4);
    for (int i = 0; i < 4; ++i) c.fillSmoothCircle(cx - 27 + i * 18, cy + 20 + (i % 2) * 12, 4, col(SNOW));
  } else if (code >= 95) {                                       // thunderstorm
    cloud(cx, cy + 4);
    c.fillTriangle(cx + 4, cy + 8, cx - 12, cy + 30, cx + 2, cy + 30, col(BOLT));
    c.fillTriangle(cx + 2, cy + 28, cx - 4, cy + 48, cx + 14, cy + 24, col(BOLT));
  } else {                                                       // drizzle, rain, showers
    cloud(cx, cy + 4);
    for (int i = 0; i < 4; ++i) drop(cx - 26 + i * 17, cy + 26 + (i % 2) * 10);
  }
}

void EyesHome::drawWeather(const HomeSettings& s, const HomeScreen::Weather& w, bool haveTime, const struct tm& t,
                           uint32_t off) {
  LGFX_Sprite& c = canvas[1];
  const uint32_t temp = col(TEMP), small = col(DATE);
  c.fillScreen(off);
  c.fillSmoothCircle(C, C, 117, col(RIM));
  c.fillSmoothCircle(C, C, 111, off);
  c.setTextDatum(textdatum_t::middle_center);
  char buf[32];
  if (!s.weather) {   // no weather wanted: a calendar page instead
    if (!haveTime) return;
    c.setTextColor(small);
    c.setFont(&fonts::FreeSansBold12pt7b);
    c.drawString(WEEKDAYS[t.tm_wday], C, C - 52);
    c.drawString(MONTHS[t.tm_mon], C, C + 56);
    c.setTextColor(temp);
    c.setFont(&fonts::FreeSansBold24pt7b);
    snprintf(buf, sizeof(buf), "%d", t.tm_mday);
    c.setTextSize(1.6f);
    c.drawString(buf, C, C + 2);
    c.setTextSize(1.0f);
    return;
  }
  if (!w.valid) {
    c.setTextColor(small);
    c.setFont(&fonts::FreeSansBold9pt7b);
    c.drawString(w.error[0] ? "no weather" : "getting weather...", C, C);
    return;
  }
  drawIcon(w.code, w.day, C, C - 38, off);

  // temperature, big, with a drawn degree ring (the font has no degree sign)
  c.setTextColor(temp);
  c.setFont(&fonts::FreeSansBold24pt7b);
  snprintf(buf, sizeof(buf), "%d", static_cast<int>(lroundf(w.temp)));
  int tw = c.textWidth(buf);
  c.drawString(buf, C - 10, C + 42);
  c.fillSmoothCircle(C - 10 + tw / 2 + 9, C + 24, 6, temp);
  c.fillSmoothCircle(C - 10 + tw / 2 + 9, C + 24, 3, off);
  c.setFont(&fonts::FreeSansBold12pt7b);
  c.drawString(s.unit == 'c' ? "C" : "F", C - 10 + tw / 2 + 26, C + 32);

  // high / low, or sunrise / sunset
  c.setTextColor(small);
  c.setFont(&fonts::FreeSansBold9pt7b);
  if (s.sun && w.sunrise[0]) {
    auto hm = [&](const char* hhmm, char* out, size_t n) {
      int h = atoi(hhmm), m = atoi(hhmm + 3);
      if (s.h24) snprintf(out, n, "%02d:%02d", h, m);
      else snprintf(out, n, "%d:%02d", h % 12 ? h % 12 : 12, m);
    };
    char up[8], down[8];
    hm(w.sunrise, up, sizeof(up));
    hm(w.sunset, down, sizeof(down));
    snprintf(buf, sizeof(buf), "%s   %s", up, down);
    int bw = c.textWidth(buf);
    c.drawString(buf, C + 6, C + 82);
    int ax = C + 6 - bw / 2 - 10;   // a small up arrow before sunrise, a down arrow before sunset
    c.fillTriangle(ax - 5, C + 86, ax + 5, C + 86, ax, C + 77, small);
    int dx = C + 6 - bw / 2 + c.textWidth(up) + c.textWidth("  ");
    c.fillTriangle(dx - 5, C + 78, dx + 5, C + 78, dx, C + 87, small);
  } else {
    snprintf(buf, sizeof(buf), "H %d   L %d", static_cast<int>(lroundf(w.hi)), static_cast<int>(lroundf(w.lo)));
    c.drawString(buf, C, C + 82);
  }
}

#endif  // DISPLAY_ROUND_EYES
