# Round eyes: design

Design for [requirements.md](requirements.md). Status: built, revision 2
(2026-12-03): Josh's answers and the architecture review folded in. The
changes are listed at the end, and what building it changed is under
"As built".

## Approach

There are two drawing paths, both ending in one panel driver:

1. **Face, idle games, drawings, assembly: unchanged code.** They still draw
   into U8g2's 128x64 1-bit buffer. A "virtual display" driver under U8g2
   receives each finished frame (U8g2's `sendBuffer` ends in a REFRESH message
   to the driver), and the eye presenter cuts it up for the two eyes. It scales
   them up with nearest-neighbour, colours them, and sends only the changed
   rows. The face, face packs, the dashboard preview and the brain need no
   change. The look is chunky pixels, which suits a 60s robot.
2. **Home screen (asleep): drawn natively in colour.** An analog clock in one
   eye and the weather in the other, each drawn on a 240x240 colour canvas.
   HomeScreen keeps doing everything else as today: time, weather fetching,
   settings, night schedule. Only what it draws changes.

```mermaid
flowchart LR
  subgraph mono["Unchanged 1-bit drawing"]
    F[Face] --> B[(U8g2 128x64 buffer)]
    G[IdleGames / drawings / assembly] --> B
  end
  B -- sendBuffer → REFRESH --> V[Virtual display driver]
  V -- contrast / power save --> P
  V --> P[Eye presenter<br/>layout · scale · colour · diff]
  H[HomeScreen<br/>time, weather, night] -- layout Home --> N[Home renderer<br/>analog clock · weather<br/>LovyanGFX sprites]
  N --> P
  P --> S[GC9A01 bus driver<br/>spi_master, 80 MHz, DMA]
  S -- CS left --> L((Left eye))
  S -- CS right --> R((Right eye))
  M[main.cpp screenTask] -- layout --> P
```

## Hardware

Both panels share clock, data, DC and reset, and each has its own chip select.
Run SCK and MOSI as a chain (board → left eye → right eye), not a star, with a
ground wire beside SCK.

| Signal | GPIO | Panels | Notes |
|---|---|---|---|
| SCK (SCL on the module) | 41 | both | freed by the OLED. Optional 33-47 Ω in series at the board end (330 Ω is too much: at 80 MHz the edges would never reach full level) |
| MOSI (SDA on the module) | 42 | both | freed by the OLED. Same optional resistor |
| DC | 2 | both | the board's blue LED on GPIO2 flickers with it (hidden in the head) |
| CS left | 1 | left | was the pan servo's |
| CS right | 3 | right | was the tilt servo's |
| RST | EN (board reset) | both | panels reset with the chip; software reset (0x01) in init too |
| VCC | 3V3 | both | Josh's modules have no regulator of their own (no 662K part), so 3.3 V only: never 5V |
| GND | GND | both | |

**Servo pins move now** in `board_freenove_s3.h`: pan to **46**, tilt to
**48**. Both are strapping or LED pins, and a servo's signal input is the
safest thing to put on them. GPIO46 must read low for USB/UART flashing. A
servo input doesn't pull it up, while a display's CS might. GPIO48 drives the
board's RGB LED. The firmware sends servo pulses at every boot (no servos are
fitted yet), so check once on the bench that the LED doesn't light up oddly.
**GPIO45** stays free. It can switch the panels' backlight later through a
small N-MOSFET (its gate pull-down keeps the strap low at reset) for a truly
dark night mode.

**Power:** each panel draws about 20-40 mA, mostly backlight. Check: no
`BROWNOUT` resets with both eyes bright, the camera streaming and the speaker
playing.

## Radio

The camera clock taught us that anything switching fast next to the board's
antenna can jam WiFi. Two parts:

- **The clock line.** The ESP32-S3 SPI clock is 80 MHz / n. Only 80 MHz keeps
  every harmonic out of channels 1, 6 and 11 (2400 and 2480 MHz). 40 MHz hits
  channel 6, and lower clocks hit all three. The GC9A01's rated write clock is
  about 66 MHz, but it commonly runs at 80 MHz on short wires. The first test
  is for clean pixels at 80 MHz on jumpers.
- **The data line.** Pixel data repeats in patterns (a run of one RGB565 colour
  repeats every 16 bits), which puts tones every 5 MHz across the band at any
  clock. The clock choice can't avoid those. Reduce the energy instead:
  - weakest drive strength on SCK and MOSI (`gpio_set_drive_capability`, level
    0): software, free
  - the series resistors above
  - short wiring, kept away from the antenna end of the board
  - sending only what changed (below). Expect about 10 ms of traffic every
    33 ms while the eye moves as a whole (talking bob, bounce, sleep breathing),
    and near none otherwise.

Test: ping with the eyes busy, on each channel the robot joins (1 and 6 so
far). If ping gets worse, add the resistors first, then reroute the wires.

## Software

### Virtual display driver (`eyes_u8x8.cpp`)

A U8x8 display callback that looks like a 128x64 display to U8g2:

| U8x8 message | Does |
|---|---|
| SETUP_MEMORY | reports 128x64 (16x8 tiles) |
| INIT | starts the panels (once) |
| DRAW_TILE | nothing: the presenter reads U8g2's buffer at REFRESH |
| REFRESH | `presenter.present()` |
| SET_CONTRAST | `presenter.setBrightness(0-255)` |
| SET_POWER_SAVE | `presenter.setPower(on/off)` |

`main.cpp` constructs `u8g2` with this driver when `DISPLAY_ROUND_EYES` is
set, with one `#if` beside the existing SSD1309 / SH1106 choice. The byte and
GPIO callbacks are stubs. `oled <cmd>` prints "not on this display" in this
build. `screen` keeps working, because it reads U8g2's buffer.

### Eye presenter (`eyes.cpp`)

`present()` runs in the caller's task, the screen task with `screenLock` held,
as `sendBuffer` does today. `main.cpp` sets the layout in `screenTask`'s
branches and in the assembly screen.

| Layout | Used for | Left eye | Right eye |
|---|---|---|---|
| **Face** | the face (awake, roaming, sleep face) | window around the left eye | window around the right eye |
| **One** | idle games, brain drawings, assembly | the whole 128x64, scaled 1.75x (224x112), centred | a closed lid: a short horizontal bar |
| **Home** | asleep, clock mode | analog clock (native) | weather (native) |

**Face windows.** Per frame, the face hands over where its eyes are:
`Face::eyeFrame()` returns the eye centres `lcx`, `rcx`, `cy` and the midline
between them. `render()` already works these out. Each panel shows a
(240 / scale)-pixel window centred on that eye's resting position, so a glance
moves the eye inside the round screen. Anything past the midline is blanked,
so the other eye never shows. In this build the face skips the mouth
(`Face::setMouth(false)`; packs unchanged). The head has a printed mouth bar,
and talking shows as the eyes' bob. Flourishes that fall outside the windows
are cropped. Scale is `EYE_SCALE`: 3 makes a 34 px eye 102 px of the 240 px
lens, and 4 makes it 136 px but crops more of each glance. Start at 3 and pick
on the bench.

**One-eye layout.** 1.75x makes the 128x64 picture 224x112. Its corners sit
125 px from the centre, about 5 px past the 120 px edge, so corner pixels clip
slightly. Drawings and games rarely use the very corners. The closed lid in
the other eye means "concentrating".

**Colour.** Lit pixels glow: each one's colour depends on how far it is from
the middle of the lens. It's a warm centre colour out to 18 px, then shades
(smoothstep) to a deeper edge colour by 62 px. Rocky's eye is ~100 px across
on the lens, so it looks like a lit tin-toy bulb. The pair of colours comes
from the emotion (`GLOW` in `eyes.cpp`); asleep uses Sleepy's. A change
fades over 250 ms, and each step of the fade sends both eyes whole.
A blue rim (#1E78FF, 111 to 117 px, anti-aliased) rings each lens, as on the
home screen, over anything lit beneath it. The background is `EYE_COLOUR_OFF`
(black) in `board_freenove_s3.h`. An IPS panel glows a little even at black.

| Emotion | Centre | Edge |
|---|---|---|
| Neutral | yellow #FFE650 | red #FF3C0A |
| Happy | pale gold #FFF5A0 | gold #FFA000 |
| Sad | pale blue #A0DCFF | blue #1E50FF |
| Angry | orange #FF9A3C | red #E00000 |
| Surprised | white | cyan #28C8FF |
| Sleepy (and asleep) | lavender #C0B0FF | violet #5032B4 |
| Thinking | mint #A0FFE6 | teal #00A0A0 |
| Curious | lime #D2FF6E | green #28B428 |
| Skeptical | yellow #FFE650 | mustard #A07800 |
| Excited | pale yellow #FFFFA0 | magenta #FF28C8 |
| Love | pale pink #FFB4DC | pink #FF1070 |
| Confused | lilac #E6B4FF | purple #9A30FF |

How it stays cheap: one lookup table, indexed by `(dx² + dy²) >> 5` (901
entries), holds the lit and background colour (rim included) for every
distance, already scaled for brightness. Expanding a pixel costs two table
reads. The tables are rebuilt on a brightness change and on each step of a
fade. The colour stays fixed to the lens, so a glance moves the eye through
the glow. The pupils stay dark, and the glint inside a pupil takes the bright
centre colour. Games and drawings (layout One) and the closed lid use the
same glow.

The home screen has its own palette (below); it takes only the background
colour and the brightness from here.

**Diff and send.** Per eye, the presenter keeps the last window it sent and
compares it source row by source row. Changed rows merge into runs. Each run
becomes a panel window (rows x scale, full 240 px width). It's expanded into
RGB565 in two ~3 KB line buffers in internal DMA memory, ping-pong, so
expanding the next rows overlaps sending the last. **Whole frames** are sent
at start, on a layout change, after power-on, and whenever the colours or the
brightness change (the home screen changes contrast at night with no layout
change; without this the eyes would come out striped).

**Budget.** A whole eye is 115 KB, 11.5 ms at 80 MHz, so 23 ms for both. The
face task's frame is 33 ms, and today's I2C transfer takes ~25 ms, so the
worst case doesn't make the screen lock any longer.

### Home renderer (`eyes_home.cpp`)

When the layout is Home, `present()` ignores the 1-bit frame. It draws two
240x240 RGB565 canvases instead, as LovyanGFX `LGFX_Sprite`s in PSRAM (used
only as drawing canvases; the panels stay on our own driver):

- **Clock eye (left):** a tin-toy dial. A blue rim, white hour bars, grey
  minute dots, gold hour, minute and second hands, and the date in light grey
  under the centre. Anti-aliased lines. 12/24 h doesn't apply to an analog
  face. The date order and weekday settings still do.
- **Weather eye (right):** the same blue rim, a large icon (sun, cloud, rain,
  snow, storm, fog, night moon) drawn from the existing weather codes, the
  temperature large, and high/low or sunrise/sunset small (the existing
  setting). It shows "no weather" or the error when there's none, as today.

**Home palette.** Set at the top of `eyes_home.cpp`, scaled by the eye
brightness (so night dimming still works):

| Part | Colour |
|---|---|
| Rim (both eyes) | blue #1E78FF |
| Clock hands and centre cap | gold #FFB400 |
| Hour bars / minute dots | white / grey #707070 |
| Date, high/low, sunrise/sunset, messages | light grey #B4B4B4 |
| Temperature, calendar day | white |
| Sun, lightning | yellow #FFD200 |
| Moon | cream #F0E6B4 |
| Clouds / fog | grey #9A9A9A / #8C8C8C |
| Raindrops | blue #3C8CFF (teardrops under a grey cloud) |
| Snow | white |

HomeScreen gets a read-only accessor, `weatherNow()`, next to `settings()`.
It still draws its 1-bit screen and calls `sendBuffer()` as before; the
presenter ignores that frame and calls the renderer instead whenever the
layout is Home and the idle screen is the clock. The night schedule, dimming and power-off still work through
SET_CONTRAST and SET_POWER_SAVE. The clock eye is redrawn once a second and
the weather eye only when the weather or the settings change, so the bus is
nearly silent while he sleeps. A whole-canvas push goes from PSRAM through the
internal line buffers, in chunks, because DMA works from internal memory in
this ESP-IDF version.

Idle games (Pong, Tetris, Frogger) are drawn like **One**. Roam uses Face
while the head looks around, and the native clock otherwise.

**LovyanGFX** is used for its sprites, anti-aliased lines, arcs and fonts.
It's a new library dependency for the Freenove env only (`lib_deps` there).
Its own panel driver isn't used.

### GC9A01 bus driver (`gc9a01.cpp`)

ESP-IDF `spi_master` on SPI2 with DMA: one bus, two devices (CS 1, CS 3),
80 MHz, mode 0. DC is set in a `pre_cb` from the transaction's user field.
After `spi_bus_initialize`, SCK and MOSI go to drive strength 0. It covers
init (the standard GC9A01 sequence: software reset, the vendor register
block, COLMOD 16-bit, MADCTL, sleep-out with its 120 ms wait, display-on),
window set, pixel push, and display on/off with sleep in/out. Waking from
sleep holds the screen lock for 120 ms, once at each night/day change, which
is fine. The init sequence is copied from a maintained open-source driver,
with attribution, not written from memory.

### Tasks

- Everything above runs in the screen task on core 1 (priority 2), like the
  OLED's I2C transfer today. SPI DMA doesn't need the CPU.
- WiFi, the camera driver, mic and speaker stay on core 0.
- `loop` stats: "face" time includes `present()`. "Longest gap between face
  frames" shows whether the eyes hold 20 fps (R6).

## Files

| File | Change |
|---|---|
| `firmware/src/gc9a01.cpp/.h` | new: SPI bus and panel driver |
| `firmware/src/eyes.cpp/.h` | new: presenter (layouts, scale, colours, diff) |
| `firmware/src/eyes_u8x8.cpp/.h` | new: U8x8 display callback |
| `firmware/src/eyes_home.cpp/.h` | new: analog clock and weather canvases |
| `firmware/src/main.cpp` | `u8g2` constructor `#if`; `eyes.setLayout()` in screenTask and the assembly screen; `oled` message in this build |
| `firmware/src/face.cpp/.h` | add `eyeFrame()` and `setMouth()`; drawing otherwise unchanged |
| `firmware/src/home_screen.cpp/.h` | read-only accessors; call the home renderer in this build |
| `firmware/include/board_freenove_s3.h` | eye pins, `EYE_SPI_HZ`, `EYE_SCALE`, colours, `DISPLAY_ROUND_EYES`; servos to 46 / 48 |
| `firmware/platformio.ini` | LovyanGFX in the Freenove env |
| `docs/breadboard.md`, `docs/fork.md` | wiring, decisions |

Every new `.cpp` is wrapped entirely in `#if DISPLAY_ROUND_EYES`, so the XIAO
build compiles exactly as before (R8). Nothing changes in `server/`.

## Build order and tests

1. **One panel:** init, colour bars, then the face window. Look for garbage at
   80 MHz on jumpers. Measure ping with a full-screen animation running.
2. **Both panels:** each its own eye. Blink, all 12 `emo`s, `demo on`. Check
   the mouth and the other eye don't show. `loop`: face gap ≤ 40 ms.
3. **Radio:** with `demo on` and the camera streaming, 3 x 20 pings averaging
   under 15 ms, on each channel the robot joins. If it fails, add resistors,
   then reroute.
4. **One layout:** `draw test`, a Pictionary drawing from the brain, each idle
   game, assembly mode.
5. **Home:** analog clock and weather (with and without a location), night dim
   and off, a settings change (whole redraw, no stripes).
6. **Power:** `demo on` + stream + `beep` at 0.7: boot reason not BROWNOUT.
   RGB LED behaviour with servo pulses on 48.
7. **Regression:** `pio run -e xiao_esp32s3`; server unit tests.

## As built

What the build changed or measured (all on the breadboard, 2026-12-03):

- **Drive strength 3, not 0.** At 80 MHz on jumpers, levels 0 and 1 gave a
  black panel, 2 scrambled pixels, 3 was clean (`EYES_DRIVE` in the board
  header). Ping stayed fine at 3, so the series resistors weren't needed.
- **MADCTL 0xC8** (rotated 180°) so the picture is upright as you face the
  robot, with the pins at the top. `GC9A01_INVERT 1` for these panels.
- **Radio:** worst-case stress (both eyes redrawn whole, continuously) pinged
  about 14 ms on average, against a 9 ms baseline and a 15 ms target. The face
  demo on both eyes: 9–13 ms.
- **Speed:** 423 whole-panel frames in 5 s (80 MHz confirmed). The face
  task's frame gap is 34–37 ms (27–30 fps).
- **Home renderer:** the clock eye is pushed whole once a second (about 12 ms
  of bus time); the weather eye only when its content changes. Canvases are
  copied from PSRAM into the two internal DMA line buffers, 12 rows at a time.
  If PSRAM can't hold the canvases, the home screen falls back to the One
  layout and a message is printed at boot.
- **Mouth off.** `Face::setMouth(false)` in this build; the printed head will
  have its own mouth.

## Phase 2 (not now)

A native colour face: smooth shapes at 240x240, a coloured iris and pupil,
lids in the body colour, a per-emotion tint. It would reuse the face state, the
home renderer's canvases and the bus driver, and need a matching dashboard
preview.

## Changes in revision 2

- Josh: the home screen becomes a native analog clock plus a weather eye,
  replacing the old "split" layout. Drawings and games go in one eye. Red to
  start. The panels have no backlight pin.
- Review: per-frame eye windows with midline blanking, and no mouth in this
  build. Whole redraw on brightness and colour changes. Data-line emissions
  handled by drive strength, resistors, wiring and diffing. Chip selects moved
  off GPIO46, which affects flashing; servos to 46/48. Every new file
  compiled out of the XIAO build. 662K regulator check for VCC. The 120 ms
  sleep-out wait.
- Not taken: a router pinned to each of channels 1, 6 and 11 for testing. The
  mesh doesn't offer channel pinning, so the robot is tested on the channels
  it joins, and channel 11 rests on the harmonic table.
