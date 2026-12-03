#include "camera.h"

#include <esp_camera.h>
#include <img_converters.h>

#include "config.h"

#ifdef CAM_PIN_XCLK   // the board header in config.h gives its own camera wiring
static const int PIN_PWDN = CAM_PIN_PWDN, PIN_RESET = CAM_PIN_RESET, PIN_XCLK = CAM_PIN_XCLK;
static const int PIN_SIOD = CAM_PIN_SIOD, PIN_SIOC = CAM_PIN_SIOC;
static const int PIN_Y9 = CAM_PIN_Y9, PIN_Y8 = CAM_PIN_Y8, PIN_Y7 = CAM_PIN_Y7, PIN_Y6 = CAM_PIN_Y6;
static const int PIN_Y5 = CAM_PIN_Y5, PIN_Y4 = CAM_PIN_Y4, PIN_Y3 = CAM_PIN_Y3, PIN_Y2 = CAM_PIN_Y2;
static const int PIN_VSYNC = CAM_PIN_VSYNC, PIN_HREF = CAM_PIN_HREF, PIN_PCLK = CAM_PIN_PCLK;
#else
// XIAO ESP32S3 Sense camera wiring (from the Arduino core's camera_pins.h).
static const int PIN_PWDN = -1, PIN_RESET = -1, PIN_XCLK = 10;
static const int PIN_SIOD = 40, PIN_SIOC = 39;
static const int PIN_Y9 = 48, PIN_Y8 = 11, PIN_Y7 = 12, PIN_Y6 = 14;
static const int PIN_Y5 = 16, PIN_Y4 = 18, PIN_Y3 = 17, PIN_Y2 = 15;
static const int PIN_VSYNC = 38, PIN_HREF = 47, PIN_PCLK = 13;
#endif

static const size_t LATEST_CAP = 64 * 1024;  // stream JPEGs: QVGA ~10 KB, VGA ~25 KB
static const size_t SNAP_CAP = 480 * 1024;   // a UXGA still is ~100-300 KB
// Sensors without a JPEG encoder (the GC0308: VGA at most) send RGB565 and the ESP32 compresses each frame itself:
// slower (tens of ms for QVGA, more for VGA), so the stream runs at fewer frames per second.
static const size_t ENC_CAP = 160 * 1024;   // a VGA frame at RAW_JPEG_QUALITY is ~30-60 KB
static const uint8_t GC0308_OUTPUT_EN = 0x25;    // see rawOutput()
static const uint8_t RAW_JPEG_QUALITY = 80;   // 0-100, higher = better (the opposite of jpeg_quality below)

struct SnapSize {
  const char* name;
  framesize_t size;
};
static const SnapSize kSnapSizes[] = {
    {"vga", FRAMESIZE_VGA}, {"svga", FRAMESIZE_SVGA}, {"xga", FRAMESIZE_XGA},
    {"sxga", FRAMESIZE_SXGA}, {"uxga", FRAMESIZE_UXGA},
};

bool Camera::begin() {
  streamSize_ = FRAMESIZE_QVGA;
  latest_ = static_cast<uint8_t*>(ps_malloc(LATEST_CAP));
  latestCap_ = latest_ ? LATEST_CAP : 0;
  snap_ = static_cast<uint8_t*>(ps_malloc(SNAP_CAP));
  if (latest_ == nullptr) {
    Serial.println(F("camera: no PSRAM for frames"));
    return false;
  }
  for (int i = 0; i < 3 && !ok_; ++i) {   // a supply dip at boot can make the first probe miss
    if (i > 0) { esp_camera_deinit(); delay(200); }
    ok_ = initSensor();
  }
  if (!ok_) Serial.println(F("camera: init failed, will keep retrying"));
  lastGoodMs_ = lastInitTryMs_ = millis();
  xTaskCreatePinnedToCore(taskEntry, "camera", 8192, this, 1, nullptr, 0);   // 8 KB: room for the software JPEG encoder
  return ok_;
}

void Camera::restart(const char* why) {
  esp_camera_deinit();
  vTaskDelay(pdMS_TO_TICKS(100));
  ok_ = initSensor();
  restarts_ = restarts_ + 1;
  lastGoodMs_ = lastInitTryMs_ = millis();
  Serial.printf("camera: %s -> restart %s (#%u)\n", why, ok_ ? "ok" : "failed", static_cast<unsigned>(restarts_));
}

bool Camera::initSensor() {
  camera_config_t cfg = {};
  cfg.ledc_channel = LEDC_CHANNEL_4;  // 0-3 are taken by the servos
  cfg.ledc_timer = LEDC_TIMER_2;
  cfg.pin_d0 = PIN_Y2;
  cfg.pin_d1 = PIN_Y3;
  cfg.pin_d2 = PIN_Y4;
  cfg.pin_d3 = PIN_Y5;
  cfg.pin_d4 = PIN_Y6;
  cfg.pin_d5 = PIN_Y7;
  cfg.pin_d6 = PIN_Y8;
  cfg.pin_d7 = PIN_Y9;
  cfg.pin_xclk = PIN_XCLK;
  cfg.pin_pclk = PIN_PCLK;
  cfg.pin_vsync = PIN_VSYNC;
  cfg.pin_href = PIN_HREF;
  cfg.pin_sccb_sda = PIN_SIOD;
  cfg.pin_sccb_scl = PIN_SIOC;
  cfg.pin_pwdn = PIN_PWDN;
  cfg.pin_reset = PIN_RESET;
#ifdef CAMERA_XCLK_HZ
  cfg.xclk_freq_hz = CAMERA_XCLK_HZ;   // the board header's choice
#else
  cfg.xclk_freq_hz = 20000000;
#endif
  cfg.pixel_format = PIXFORMAT_JPEG;
  // Buffers sized for the biggest still (UXGA, 1600x1200); the stream runs at VGA or QVGA (the brain picks) and a
  // snapshot switches up for one frame.
  cfg.frame_size = FRAMESIZE_UXGA;
  cfg.jpeg_quality = 12;            // 0-63, lower = better; 12 is ~25 KB for a VGA frame
  cfg.fb_count = 2;
  cfg.fb_location = CAMERA_FB_IN_PSRAM;
  cfg.grab_mode = CAMERA_GRAB_LATEST;

  // Raw frames have a fixed size, set here: the driver's buffers can't change size later (set_framesize breaks it),
  // so a new size means a restart (useRawSize).
  framesize_t rawSize = static_cast<framesize_t>(rawSize_ >= 0 ? rawSize_ : streamSize_);
  // Raw frames also capture only on demand (one buffer, refilled once it's handed back): left free-running, the
  // driver copies ~30 raw frames a second into PSRAM on WiFi's core, and the link stalled for seconds at a time.
  auto useRaw = [&]() {
    cfg.pixel_format = PIXFORMAT_RGB565;
    cfg.frame_size = rawSize;
    cfg.fb_count = 1;
    cfg.grab_mode = CAMERA_GRAB_WHEN_EMPTY;
  };
  if (raw_) useRaw();   // known from an earlier try: don't ask for JPEG again (each failed try costs ~0.5 s)
  esp_err_t err = esp_camera_init(&cfg);
  if (err != ESP_OK && !raw_) {
    // No JPEG on this sensor (ESP_ERR_NOT_SUPPORTED): take raw frames and encode them here.
    esp_camera_deinit();
    useRaw();
    err = esp_camera_init(&cfg);
    if (err == ESP_OK) {
      raw_ = true;
      if (enc_ == nullptr) enc_ = static_cast<uint8_t*>(ps_malloc(ENC_CAP));
      Serial.println(F("camera: no JPEG on this sensor, encoding frames in software (VGA at most)"));
    }
  }
  if (err != ESP_OK) return false;
  rawSize_ = raw_ ? rawSize : -1;
  outputOn_ = -1;
  if (raw_) {
    sensor_t* gs = esp_camera_sensor_get();
    if (gs != nullptr && gs->id.PID == GC0308_PID) {
      gs->set_reg(gs, 0xFE, 0xFF, 0x00);
      int v = gs->get_reg(gs, GC0308_OUTPUT_EN, 0xFF);
      if (v > 0) {
        outputOn_ = v;
        // let the buffer the driver may be filling finish, then hand it back with the outputs off
        camera_fb_t* fb = esp_camera_fb_get();
        rawOutput(false);
        if (fb) esp_camera_fb_return(fb);
      }
      Serial.printf("camera: GC0308 output register 0x%02x, off between frames%s\n", v, v > 0 ? "" : " NOT supported");
    }
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s != nullptr) {
    s->set_vflip(s, CAMERA_VFLIP ? 1 : 0);
    s->set_hmirror(s, CAMERA_HMIRROR ? 1 : 0);
    if (!raw_) s->set_framesize(s, static_cast<framesize_t>(streamSize_));
    switch (s->id.PID) {
      case OV2640_PID: strlcpy(model_, "OV2640", sizeof(model_)); break;
      case OV3660_PID: strlcpy(model_, "OV3660", sizeof(model_)); break;
      case OV5640_PID: strlcpy(model_, "OV5640", sizeof(model_)); break;
      case GC0308_PID: strlcpy(model_, "GC0308", sizeof(model_)); break;
      default: snprintf(model_, sizeof(model_), "PID %04x", s->id.PID); break;
    }
  }

  return true;
}

namespace {
struct EncodeTarget {
  uint8_t* buf;
  size_t cap;
  size_t len;
};
size_t encodeOut(void* arg, size_t index, const void* data, size_t len) {
  EncodeTarget* t = static_cast<EncodeTarget*>(arg);
  if (index + len > t->cap) return 0;   // too big: stops the encoder
  memcpy(t->buf + index, data, len);
  t->len = index + len;
  return len;
}
}  // namespace

// GC0308 register 0x25 (page 0) switches its data, sync and pixel-clock outputs. The camera driver's task sits on
// WiFi's core at high priority and handles every chunk a raw sensor sends, wanted or not (its queue overflowed
// non-stop). So between frames the sensor's outputs are off and the driver has nothing to do. (The link stalls of
// 2026-12-03 turned out to be radio noise from the camera clock: CAMERA_XCLK_HZ in the board header.)
void Camera::rawOutput(bool on) {
  sensor_t* s = esp_camera_sensor_get();
  if (s == nullptr || outputOn_ < 0) return;
  s->set_reg(s, 0xFE, 0xFF, 0x00);   // register page 0
  s->set_reg(s, GC0308_OUTPUT_EN, 0xFF, on ? outputOn_ : 0x00);
}

// One frame: on a raw sensor, outputs on just long enough for one whole fresh frame (the driver starts at the next
// frame boundary, and the one buffer is empty because the last frame was handed back while the outputs were off).
camera_fb_t* Camera::grab() {
  if (!raw_ || outputOn_ < 0) return esp_camera_fb_get();
  rawOutput(true);
  camera_fb_t* fb = esp_camera_fb_get();
  rawOutput(false);
  return fb;
}

// Raw sensors: restart the camera at this frame size unless it's already there. False if it didn't come back.
bool Camera::useRawSize(framesize_t size) {
  if (rawSize_ == size) return true;
  esp_camera_deinit();
  vTaskDelay(pdMS_TO_TICKS(50));
  rawSize_ = size;
  ok_ = initSensor();
  for (int i = 0; ok_ && i < 2; ++i) {   // the first frames after a start are dark while the exposure settles
    camera_fb_t* fb = grab();
    if (fb) esp_camera_fb_return(fb);
  }
  lastGoodMs_ = lastInitTryMs_ = millis();
  return ok_;
}

// The frame as a JPEG: the sensor's own, or (raw sensors) compressed into enc_. Null if it can't be had.
const uint8_t* Camera::jpegOf(camera_fb_t* fb, size_t* len) {
  if (fb->format == PIXFORMAT_JPEG) {
    *len = fb->len;
    return fb->buf;
  }
  if (enc_ == nullptr) return nullptr;
  EncodeTarget t{enc_, ENC_CAP, 0};
  if (!frame2jpg_cb(fb, RAW_JPEG_QUALITY, encodeOut, &t)) return nullptr;
  *len = t.len;
  return enc_;
}

void Camera::setStreaming(bool on, float fps) {
  if (fps < 0.5f) fps = 0.5f;
  if (fps > 20.0f) fps = 20.0f;
  intervalMs_ = static_cast<uint32_t>(1000.0f / fps);
  streaming_ = on;
}

size_t Camera::takeFrame(uint8_t* out, size_t cap) {
  size_t n = 0;
  portENTER_CRITICAL(&lock_);
  if (fresh_ && latestLen_ <= cap) {
    n = latestLen_;
    memcpy(out, latest_, n);
    fresh_ = false;
  }
  portEXIT_CRITICAL(&lock_);
  return n;
}

bool Camera::setStreamSize(const char* size) {
  framesize_t f;
  if (!strcasecmp(size, "qvga")) f = FRAMESIZE_QVGA;
  else if (!strcasecmp(size, "vga")) f = FRAMESIZE_VGA;
  else return false;
  if (f != streamSize_) {
    streamSize_ = f;
    streamSizeChanged_ = true;   // the camera task applies it
  }
  return true;
}

const char* Camera::streamSize() const { return streamSize_ == FRAMESIZE_VGA ? "vga" : "qvga"; }

bool Camera::requestSnapshot(const char* size) {
  for (const SnapSize& s : kSnapSizes) {
    if (!strcasecmp(size, s.name)) {
      if (snap_ == nullptr || !ok_) return false;
      snapReady_ = false;
      snapWanted_ = s.size;
      return true;
    }
  }
  return false;
}

// In the camera task: switch up, let the sensor settle (the first frames after a size change are the old size or
// half-exposed), keep one, switch back.
void Camera::takeSnapshot() {
  framesize_t want = static_cast<framesize_t>(snapWanted_);
  snapWanted_ = -1;
  if (raw_) {
    if (want > FRAMESIZE_VGA) want = FRAMESIZE_VGA;   // the most a raw (GC0308) sensor gives
    uint32_t t0 = millis();
    if (useRawSize(want)) {
      camera_fb_t* fb = grab();
      size_t len = 0;
      const uint8_t* jpg = fb ? jpegOf(fb, &len) : nullptr;
      if (jpg != nullptr && len <= SNAP_CAP) {
        memcpy(snap_, jpg, len);
        snapLen_ = len;
        snapMs_ = millis() - t0;
        snapReady_ = true;
      }
      if (fb) esp_camera_fb_return(fb);
    }
    useRawSize(static_cast<framesize_t>(streamSize_));   // back to the stream's size
    return;
  }
  sensor_t* s = esp_camera_sensor_get();
  if (s == nullptr) return;
  uint32_t t0 = millis();
  s->set_framesize(s, want);
  for (int i = 0; i < 2; ++i) {
    camera_fb_t* fb = esp_camera_fb_get();
    if (fb) esp_camera_fb_return(fb);
  }
  camera_fb_t* fb = esp_camera_fb_get();
  if (fb != nullptr) {
    size_t len = 0;
    const uint8_t* jpg = jpegOf(fb, &len);
    if (jpg != nullptr && len <= SNAP_CAP) {
      memcpy(snap_, jpg, len);
      snapLen_ = len;
      snapMs_ = millis() - t0;
      snapReady_ = true;
    }
    esp_camera_fb_return(fb);
  }
  s->set_framesize(s, static_cast<framesize_t>(streamSize_));
  fb = esp_camera_fb_get();  // drop the frame already on its way at the big size
  if (fb) esp_camera_fb_return(fb);
  lastGoodMs_ = millis();
}

void Camera::taskEntry(void* self) { static_cast<Camera*>(self)->task(); }

void Camera::task() {
  for (;;) {
    uint32_t now = millis();
    if (!ok_) {                                   // not up yet (or a restart failed): retry every 3 s
      if (now - lastInitTryMs_ >= 3000) restart("not running");
      vTaskDelay(pdMS_TO_TICKS(100));
      continue;
    }
    if (snapWanted_ >= 0) {
      takeSnapshot();
      continue;
    }
    if (streamSizeChanged_) {
      streamSizeChanged_ = false;
      if (raw_) {
        useRawSize(static_cast<framesize_t>(streamSize_));
        continue;
      }
      sensor_t* s = esp_camera_sensor_get();
      if (s != nullptr) s->set_framesize(s, static_cast<framesize_t>(streamSize_));
      camera_fb_t* fb = esp_camera_fb_get();   // the old size, still in the pipe
      if (fb) esp_camera_fb_return(fb);
      lastGoodMs_ = millis();
      continue;
    }
    if (!streaming_) {
      lastGoodMs_ = now;                          // idle is not a stall
      vTaskDelay(pdMS_TO_TICKS(50));
      continue;
    }
    uint32_t t0 = millis();
    camera_fb_t* fb = grab();
    if (fb != nullptr) {
      size_t len = 0;
      const uint8_t* jpg = jpegOf(fb, &len);
      if (jpg != nullptr && len <= latestCap_) {
        portENTER_CRITICAL(&lock_);
        memcpy(latest_, jpg, len);
        latestLen_ = len;
        fresh_ = true;
        portEXIT_CRITICAL(&lock_);
        captured_ = captured_ + 1;
      }
      esp_camera_fb_return(fb);
      lastGoodMs_ = millis();
    } else if (millis() - lastGoodMs_ > 2500) {
      restart("no frames for 2.5 s");
      continue;
    }
    uint32_t spent = millis() - t0;
    uint32_t interval = intervalMs_;
    vTaskDelay(pdMS_TO_TICKS(spent < interval ? interval - spent : 1));
  }
}
