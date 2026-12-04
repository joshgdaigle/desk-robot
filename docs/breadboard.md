# Breadboard head (proof of concept)

The head's electronics on a breadboard: no body and no servos. This build uses a Freenove ESP32-S3
board and a separate INMP441 mic instead of upstream's XIAO ESP32S3 Sense.
The firmware's default PlatformIO env, `freenove_s3`, is set up for them.

## Parts

- Freenove ESP32-S3-WROOM board (N8R8) with its camera fitted. It has a PCB
  antenna, so there's nothing to clip on. Leave its microSD slot empty: the mic
  uses those pins.
- 2.42" SSD1309 OLED, the 4-pin I2C version (GND, VCC, SCL, SDA).
- INMP441 I2S microphone.
- MAX98357A amp and a small 4–8 Ω speaker.

The board is wide. If it covers every hole on one side of the breadboard,
straddle the gap between two breadboards.

Pins are labelled by GPIO number on the board. The full map, and why each pin
was picked, is in `firmware/include/board_freenove_s3.h`.

## Wiring

Wire with USB unplugged. Go by the printed labels: pin order varies by maker.

| Board pin | To |
|---|---|
| 3V3 | both eyes VCC, mic VDD |
| GND | both eyes GND, mic GND, mic L/R, amp GND |
| 41 | both eyes SCL (SPI clock) |
| 42 | both eyes SDA (SPI data) |
| 2 | both eyes DC |
| 1 | left eye CS |
| 3 | right eye CS |
| EN | both eyes RST |
| 39 | mic SCK |
| 38 | mic WS |
| 40 | mic SD |
| 5V | amp VIN |
| 21 | amp BCLK |
| 47 | amp LRC |
| 14 | amp DIN |

The eyes are two round GC9A01 screens (240x240). They share every wire except
CS, and "left" means the robot's left as you face him. These panels have no
backlight pin and no regulator, so VCC goes to 3V3 only, never 5V. No series
resistors: the firmware drives the clock and data lines at full strength
(`EYES_DRIVE 3`), which was the only setting that gave clean pixels at 80 MHz
on jumpers. The first proof of concept used the 2.42" OLED on 41 (SDA) and 42
(SCL); the firmware for it is still there with `DISPLAY_ROUND_EYES 0`.

The mic's L/R pin must go to GND (it picks the left channel). Left floating,
the mic hears nothing. The speaker's + and − go to the amp's output terminals
only, never to ground. The amp's GAIN and SD pins stay unconnected.

Power is the board's own USB-C, and nothing else. The 470 µF capacitor and
1N5817 diode in the README are for the servos and the separate 5 V supply, so
they are not needed yet. Add them before either one.

Before plugging in, check with a multimeter that neither 5V nor 3V3 beeps to GND.

## Test in stages

Use the USB-C port labelled **UART**: the serial console is on it. Flash the
bare board first, then add the screen, then the mic, then the amp. Unplug USB
before each change.

```bash
cd firmware
pio run -t upload
pio device monitor      # 115200 baud; Ctrl+C to leave
```

If the upload can't find the board: hold BOOT, plug in USB, let go, and retry.
Opening the serial console resets the board (the USB chip's auto-reset), so the
brain sees it reconnect.

| Stage | Type | Expect |
|---|---|---|
| Bare board | (power-up) | `camera: ready (GC0308)`. Just before it, `JPEG format is not supported` and a note that frames are encoded in software: that's expected (see below) |
| | `help`, `temp` | the command list; the chip temperature |
| | `snap` | `snap: ... bytes (ok)`, about 7 KB |
| + eyes | (power-up) | `eyes: panels started`; an analog clock in the left eye, the weather (or "waiting") in the right |
| | `eyes bars` | colour bars, red at the top as you face the robot |
| | `sleep off` | the face replaces the clock: one eye on each screen |
| | `emo happy`, `demo on` | the faces change |
| + mic | `miclevel` | levels that move when you talk. Speech at arm's length should be about 0.02–0.1; change `MIC_GAIN` if not |
| + amp and speaker | `volume 0.3`, then `beep` | a tone |

## The camera

The camera that came with the board is a GC0308: 640x480 at most, and no
JPEG encoder. The firmware takes raw frames and compresses them itself, so:

- Pictures are 640x480 at most. A request for a bigger "sharp still" gets 640x480.
- Changing the picture size restarts the camera, about half a second each time.
- The stream runs at about 2.5 frames a second at 640x480 (a JPEG camera does 10).
- The camera's clock is 25 MHz, not upstream's 20 MHz. At 20 MHz its radio noise
  lands inside WiFi channel 6 and jams the board's antenna: ping went from 8 ms
  to hundreds of ms and the brain link stalled. 25 MHz stays clear of channels 1,
  6 and 11. If the link turns slow on another channel, see `CAMERA_XCLK_HZ` in
  `firmware/include/board_freenove_s3.h`.
- The dashboard's camera rotation (Settings) is 180 for the breadboard, where the
  board sits so the camera looks out upside down. Set it again once the camera is
  in the head.

An OV2640 or OV3660 module plugs into the same connector and works with no
code change. That swap is parked as a future upgrade.

Then add WiFi and the brain: README,
[Connect the robot to the brain](../README.md#connect-the-robot-to-the-brain).

`pan`, `tilt` and `center` do nothing visible without servos; that is harmless.
Leave face tracking off ("stop tracking").
