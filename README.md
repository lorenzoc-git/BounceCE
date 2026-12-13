# BounceCE

A C port of the original J2ME Nokia Bounce (176×208) for the [TI-84 Plus CE](https://education.ti.com/en/products/calculators/graphing-calculators/ti-84-plus-ce) using the [CE C/C++ Toolchain](https://ce-programming.github.io/toolchain/).

The playfield uses a 160×96 view, drawn at 2× (320×192) to fill the calculator’s width, with the HUD in the remaining space below. Physics and tile behavior follow the decompiled J2ME sources, including the original tick rate.

![Main menu](screenshots/mainmenu.png)

![Level 1](screenshots/level1.png)

![Level 2](screenshots/level2.png)

![Level 3](screenshots/level3.png)

## Requirements

- [CE C/C++ Toolchain](https://github.com/CE-Programming/toolchain/releases) (`cedev-config` on your `PATH`)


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


## Controls

| Key | Action |
|-----|--------|
| Left / Right (or 4 / 6) | Move |
| Up (or 2 / 2nd) | Bounce |
| Clear / Mode | Pause |
| 2nd / Enter | Select menu item |
| Del | Quit from the menu |

## License / credits

Gameplay, levels, and assets originate from Nokia’s Bounce. This is an unofficial fan port for educational use on the TI-84 Plus CE.
