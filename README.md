# BounceCE

A C port of the original J2ME Nokia Bounce (176×208) for the [TI-84 Plus CE](https://education.ti.com/en/products/calculators/graphing-calculators/ti-84-plus-ce) using the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/).

The playfield keeps the original 128×96 tile view, drawn at 2× (256×192) and centered on the calculator’s 320×240 screen. Physics and tile behavior follow the decompiled J2ME sources, including the original tick rate.

![Level 1](level1.png)

![Level 2](level2.png)

## Requirements

- [CE C/C++ Toolchain](https://github.com/CE-Programming/toolchain/releases) (`cedev-config` on your `PATH`)
- Python 3 (only if regenerating assets)

## Build

From a CE toolchain prompt (`cedev.bat` on Windows, or with `CEdev/bin` on `PATH`):

```bash
make gfx
make
```

Output lands in `bin/`:

| File | Description |
|------|-------------|
| `BOUNCE.8xp` | Program |
| `BNCEGFX.8xv` | Sprites and palette AppVar |
| `BNCELVL.8xv` | All 11 levels AppVar |

Transfer **all three** to the calculator (or CEmu). The program will not start without the AppVars.

After changing sprites or levels:

```bash
python tools/gen_assets.py
make gfx
make
```

## Controls

| Key | Action |
|-----|--------|
| Left / Right (or 4 / 6) | Move |
| Up (or 2 / 2nd) | Bounce |
| Clear / Mode | Pause |
| 2nd / Enter | Select menu item |
| Del | Quit from the menu |

## Project layout

- `src/` — game source (C and asm)
- `tools/gen_assets.py` — rebuilds level and tile assets from original data
- `bounce_deconst/` — decompiled J2ME reference (levels, sprites, English strings)
- `bounce/` — original Bounce resource dump

## License / credits

Gameplay, levels, and assets originate from Nokia’s Bounce. This is an unofficial fan port for educational use on the TI-84 Plus CE.
