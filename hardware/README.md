# hardware/

OpenSCAD designs for this fork's body: a retro 1960s tin-toy robot shell that
replaces the original V2 head and base. The electronics inside (ESP32, OLED,
pan-tilt servos, speaker, camera) stay the same as upstream; the wiring is on
perfboard instead of the custom PCBs.

## Layout

- `*.scad`: one file per printed part (head, body, neck mount, and so on).
- `lib/`: shared modules (rivets, panel seams, screw bosses, part dimensions).
- `stl/`: exported STLs. Regenerate them from the `.scad` files rather than
  editing them by hand.

## Printing

Printer: Creality Ender 3 Neo, 220 x 220 x 250 mm bed. Keep every part inside
that volume, or split it into pieces that bolt or glue together.

## Export

```bash
openscad -o stl/head.stl head.scad
```

Component sizes the shell must fit come from [docs/wiring.md](../docs/wiring.md).
