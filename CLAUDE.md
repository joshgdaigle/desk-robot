# CLAUDE.md

Josh's AI desk robot, forked from Casey Grothaus's
[desk-robot](https://github.com/cgro00/desk-robot) (v2.2, MIT). The `upstream`
remote points at the original; `origin` is the fork (joshgdaigle/desk-robot).

## What stays from upstream

- `firmware/`: ESP32 firmware (PlatformIO). Keep changes small so upstream
  fixes still merge.
- `server/`: the Python brain (speech-to-text, LLM, voice, dashboard on
  port 8766, robot WebSocket on 8765, brain's own page on 8767).

## What is different in this build

- **Look:** a retro 1960s tin-toy robot, not Rocky's black V2 shell.
- **Body:** designed from scratch in OpenSCAD in `hardware/`. Printed on a
  Creality Ender 3 Neo (220 x 220 x 250 mm bed), so parts must fit that.
- **Electronics:** a Freenove ESP32-S3-WROOM (N8R8) and an INMP441 I2S mic
  instead of the XIAO ESP32S3 Sense. Pins are in
  `firmware/include/board_freenove_s3.h` (PlatformIO env `freenove_s3`, the
  default). Breadboard first (`docs/breadboard.md`), perfboard later. The 2.42"
  OLED gets replaced by two round GC9A01 eyes after the breadboard works.
- **AI:** Claude through the Anthropic API. `server/.env` sets
  `LLM_BASE_URL=https://api.anthropic.com/v1/` and `LLM_MODEL=claude-haiku-5-5`;
  the server's OpenAI-compatible client talks to that endpoint.
- **Machine:** macOS, Python 3.13 (Homebrew), venv in `server/.venv`.

## Common commands

```bash
cd server && .venv/bin/python launcher.py              # dashboard at http://localhost:8766/
cd server && .venv/bin/python -m unittest tests/test_*.py   # unit tests, no hardware needed
cd firmware && pio run -t upload && pio device monitor   # board on its UART port
openscad -o hardware/stl/<part>.stl hardware/<part>.scad
```

## Rules

- Never commit `server/.env`, `firmware/include/secrets.h` or `firmware/.pio/`
  (the build output contains the WiFi password). Check `git status` before
  every commit.
- Never print API keys, `ROBOT_TOKEN` or WiFi passwords in the chat. Do not
  `cat` `.env` or `secrets.h`; mask values when checking them.
- The fork is public (GitHub forks of public repos can't be private), so
  anything committed is visible to everyone.
