# Round eyes: requirements

Replace the single 2.42" 128x64 mono OLED with two 1.28" round colour screens
(GC9A01, 240x240, SPI), one per eye, on the Freenove ESP32-S3 breadboard build
([../breadboard.md](../breadboard.md)). Status: proposed, revision 2, 2026-12-03.

## Context

- The face code (`firmware/src/face.cpp`) draws both eyes, the mouth and the
  flourishes on one 128x64 1-bit buffer through U8g2. The dashboard's face
  preview (`server/brain/dashboard.html`, `faceRender`) draws the same pixels.
- The same buffer also carries the home screen (clock, date, weather), three
  self-playing idle games, the brain's drawings (Pictionary, "draw a ..."; a
  128x64 XBM), the assembly screen, and the `screen` console dump.
- The board's printed antenna sits next to the camera and the breadboard
  wiring. A 20 MHz camera clock jammed WiFi channel 6 (ping 8 ms to 80-600 ms);
  fixed by moving to 25 MHz (see `board_freenove_s3.h`).
- The robot is a 1960s tin toy: round yellow eyes with red rims. The rims will
  be printed bezels; the screens supply the lens.

## Requirements

| # | Requirement |
|---|---|
| R1 | Two GC9A01 240x240 round panels are the eyes, left and right. The 2.42" OLED is removed. |
| R2 | Everything the OLED shows today still works: the face (12 emotions, face packs, blinks, gaze, pupils, sleep, talking; the on-screen mouth is dropped for the head's printed mouth bar), the home screen with night dimming and switch-off (a faint backlight glow remains: no backlight pin), the idle games, the brain's drawings, the assembly screen and the `screen` dump. |
| R3 | No change to the brain or the dashboard is needed. Face packs, settings and the drawing protocol stay as they are. |
| R4 | The eyes are in colour and suit the tin-toy look (red on black to start), set in one place. Asleep, one eye is an analog clock and the other shows the weather. |
| R5 | WiFi does not get worse: average ping to the robot stays under 15 ms with the eyes animating, on channels 1, 6 and 11 (tested on the channels the robot joins; 11 by the harmonic table). |
| R6 | The face animates at 20 frames a second or more, without starving the link, speaker or mic (the `loop` stats stay as they are now). |
| R7 | Uses only spare pins: the camera, mic and amp keep theirs, and two pins stay free for neck servos later. |
| R8 | Upstream stays mergeable: the change sits behind the board's build flag; the XIAO build compiles and behaves as before. |
| R9 | Runs on the board's USB power, with the eyes' backlights included. |

## Not in this step

- A new, native colour eye renderer (smooth shapes, coloured iris and pupil).
  This step keeps the existing pixel face; a native renderer is a possible
  second phase.
- A round-eye preview in the dashboard.
- The printed head and bezels, and neck motors.

## Decisions (Josh, 2026-12-03)

- Asleep: an **analog clock in one eye and the weather in the other**, drawn
  natively in colour (this replaces the "split" idea).
- Brain drawings and idle games: shown in **one eye** for now.
- Eye colour: **red** on black to start.
- The modules have no regulator of their own (no 662K part): **VCC on 3V3**.
- The panels have **no backlight pin**: night "off" leaves a faint glow until
  a backlight switch is added (GPIO45 is kept free for it).

## Still open

- Eye size on the lens (`EYE_SCALE` 3 or 4): pick on the bench.
