#pragma once

// This fork's board: Freenove ESP32-S3-WROOM (N8R8, FNK0085) and a separate INMP441 I2S microphone. The camera that
// came with it is a GC0308 (PID 0x9B at 0x21, found 2026-12-03): VGA at most and no JPEG encoder, so camera.cpp takes
// raw frames and compresses them itself. An OV2640/OV3660 module fits the same connector and needs no change.
// Picked by `-DBOARD_FREENOVE_S3=1` (the freenove_s3 env in platformio.ini); config.h includes this
// instead of the XIAO pin map.
//
// Taken on this board: camera 4-13, 15-18 · octal PSRAM 35-37 · USB 19/20 · UART0 (the "UART" USB-C port) 43/44 ·
// RGB LED 48 · BOOT 0. GPIO 45/46 are strapping pins: left free. The microSD slot (38-40) is reused for the mic, so
// leave it empty.
//
//   GPIO41  I2C SDA  → OLED SDA
//   GPIO42  I2C SCL  → OLED SCL
//   GPIO21  I2S BCLK → MAX98357A BCLK
//   GPIO47  I2S LRC  → MAX98357A LRC
//   GPIO14  I2S DIN  → MAX98357A DIN
//   GPIO39  mic SCK  → INMP441 SCK
//   GPIO38  mic WS   → INMP441 WS
//   GPIO40  mic SD   ← INMP441 SD      (INMP441 L/R to GND = left channel)
//   GPIO1   pan servo signal  (later)
//   GPIO3   tilt servo signal (later)

constexpr uint8_t PIN_I2C_SDA = 41;
constexpr uint8_t PIN_I2C_SCL = 42;

constexpr uint8_t PIN_I2S_BCLK = 21;
constexpr uint8_t PIN_I2S_LRC = 47;
constexpr uint8_t PIN_I2S_DIN = 14;

#define MIC_INMP441 1
constexpr uint8_t PIN_MIC_SCK = 39;
constexpr uint8_t PIN_MIC_WS = 38;
constexpr uint8_t PIN_MIC_SD = 40;
// Software gain on the top 16 bits of the INMP441's 24-bit samples. Tune with `miclevel`: normal speech at arm's
// length should show about 0.02-0.1; loud speech must not clip.
constexpr float MIC_GAIN = 4.0f;

constexpr uint8_t PIN_SERVO_PAN = 1;
constexpr uint8_t PIN_SERVO_TILT = 3;

// The camera's clock. Its harmonics (every multiple of it) that land inside the WiFi channel jam the board's PCB
// antenna, which sits right by the camera: at 20 MHz (2440 MHz is in channel 6) ping went from 8 ms to 80-600 ms and
// the link stalled for seconds. 25 MHz has no multiple inside channels 1, 6 or 11 (2400/2425/2450/2475 MHz), the
// ones mesh routers use; measured 2026-12-03 on channel 6: 9-12 ms. On another channel, pick a clock whose
// multiples miss it (channel center 2412 + 5 x (n - 1) MHz, +-11 MHz).
#ifndef CAMERA_XCLK_HZ
#define CAMERA_XCLK_HZ 25000000
#endif

// The brain mirrors every frame back (CAMERA_MIRROR in server/brain/config.py, for upstream's camera), so this
// sensor mirrors too: text read through the camera came out backwards without it.
constexpr bool CAMERA_VFLIP = false;
constexpr bool CAMERA_HMIRROR = true;

// Camera wiring: same as Espressif's ESP32-S3-EYE (CAMERA_MODEL_ESP32S3_EYE in the core's camera_pins.h).
#define CAM_PIN_PWDN -1
#define CAM_PIN_RESET -1
#define CAM_PIN_XCLK 15
#define CAM_PIN_SIOD 4
#define CAM_PIN_SIOC 5
#define CAM_PIN_Y9 16
#define CAM_PIN_Y8 17
#define CAM_PIN_Y7 18
#define CAM_PIN_Y6 12
#define CAM_PIN_Y5 10
#define CAM_PIN_Y4 8
#define CAM_PIN_Y3 9
#define CAM_PIN_Y2 11
#define CAM_PIN_VSYNC 6
#define CAM_PIN_HREF 7
#define CAM_PIN_PCLK 13
