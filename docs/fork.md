# This fork

Forked from [cgro00/desk-robot](https://github.com/cgro00/desk-robot) at
release v2.2 (commit `7856b55`). The firmware and Python brain are upstream's;
everything below is what this build changes.

## Decisions

| Choice | Instead of | Why |
|---|---|---|
| Retro 1960s tin-toy look, OpenSCAD body in [`hardware/`](../hardware/) | Upstream's V2 printed shell | Our own design; OpenSCAD keeps it parametric and diffable in git |
| Perfboard wiring | Custom PCBs | No PCB order needed; same parts and pins as [wiring.md](wiring.md) |
| Claude via the Anthropic API | OpenRouter (upstream default) | Direct account and billing; set by `LLM_BASE_URL` and `LLM_MODEL` in `server/.env`, no code change |
| Freenove ESP32-S3-WROOM (N8R8) + INMP441 mic; `freenove_s3` env, pins in `firmware/include/board_freenove_s3.h` | XIAO ESP32S3 Sense (its PDM mic and camera on one tiny board) | The parts on hand. Upstream's XIAO build still compiles (`pio run -e xiao_esp32s3`); the board header and an I2S-mic mode keep upstream files' changes small |
| Keep the GC0308 camera that came with the board; software JPEG in `camera.cpp` | Buying an OV2640/OV3660 (drop-in) | No spend yet. Costs: 640x480 at most, a restart per size change, lower frame rate. Swap later |
| Camera clock 25 MHz on the Freenove board (`CAMERA_XCLK_HZ`) | 20 MHz | At 20 MHz a harmonic sits in WiFi channel 6 and jammed the PCB antenna (link stalls of seconds); 25 MHz misses channels 1, 6 and 11 |
| ESP32 platform pinned to 6.13.0 in `firmware/platformio.ini` | Unpinned (upstream) | 9.0.0 drops `driver/i2s.h` and `driver/mcpwm.h`, so the firmware doesn't compile on it |
| Two round GC9A01 eyes on our own SPI driver (`gc9a01.cpp`, `eyes.cpp`), design in [eyes/architecture.md](eyes/architecture.md) | The 2.42" OLED | The tin-toy look. Upstream's face, games and drawings still draw to a 128x64 U8g2 buffer; a virtual display cuts it into two eyes, so upstream files barely change |
| Home screen drawn natively in colour on the eyes: analog clock left, weather right (`eyes_home.cpp`, LovyanGFX sprites) | Upstream's 1-bit clock screen scaled up | Readable from across the desk and fits round screens. Games and drawings still use the 1-bit path, in the left eye |
| Eyes glow in a colour per emotion, yellow-to-red by default (`GLOW` in `eyes.cpp`), with a blue rim | Upstream's white OLED; then flat red | Tin-toy look: yellow eyes with red rims, and the mood shows in the colour |
| `OLED_FLIP` false | true | Upstream's head holds the screen upside down; ours is upright on the [breadboard](breadboard.md) |
| Python 3.13 from Homebrew | Any Python 3 | Pinned so the venv matches across rebuilds |

## Build order

1. Breadboard head with the stock 2.42" screen: [breadboard.md](breadboard.md).
2. Two round colour screens as the eyes, replacing the 2.42" screen.
3. Printed tin-toy body, fixed head at first.

## Pulling upstream changes

```bash
git fetch upstream
git log --oneline main..upstream/main   # what's new
git merge upstream/main
cd server && .venv/bin/pip install -r requirements.txt && .venv/bin/python -m unittest tests/test_*.py
```

## Security notes

The fork is public on GitHub, because forks of public repos can't be made private.
`server/.env`, `firmware/include/secrets.h` and `firmware/.pio/` are git-ignored
by upstream's `.gitignore`; check `git status` before every commit anyway.
