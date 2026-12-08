#!/usr/bin/env python3
"""Slice Bounce sprites, bake Nokia transforms, and emit AppVar/level data."""

from __future__ import annotations

import shutil
import struct
import subprocess
import sys
import tempfile
from pathlib import Path

from PIL import Image, ImageDraw

ROOT = Path(__file__).resolve().parents[1]
RES = ROOT / "bounce_deconst" / "resources"
GFX = ROOT / "src" / "gfx"
SRC = ROOT / "src"

TILE = 12
TRANS = (255, 0, 128, 255)
BG = (176, 224, 240, 255)          # 0xB0E0F0
WATER = (16, 96, 176, 255)         # 0x1060B0
SPIKE_DRY = BG
SPIKE_WET = WATER
DOOR_A = (252, 157, 158, 255)      # 16555422
DOOR_B = (227, 58, 63, 255)        # 14891583
DOOR_C = (194, 132, 142, 255)      # 12747918


def java_rgb(value: int) -> tuple[int, int, int, int]:
    if value < 0:
        value += 1 << 32
    return ((value >> 16) & 255, (value >> 8) & 255, value & 255, 255)


def nokia_transform(img: Image.Image, mode: int) -> Image.Image:
    if mode == 0:
        return img.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
    if mode == 1:
        return img.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    if mode == 2:
        return img.transpose(Image.Transpose.FLIP_LEFT_RIGHT).transpose(Image.Transpose.FLIP_TOP_BOTTOM)
    if mode == 3:  # Nokia ROTATE_90 is 90° CCW
        return img.transpose(Image.Transpose.ROTATE_90)
    if mode == 4:
        return img.transpose(Image.Transpose.ROTATE_180)
    if mode == 5:  # Nokia ROTATE_270 is 90° CW
        return img.transpose(Image.Transpose.ROTATE_270)
    return img.copy()


def paste_rgba(dst: Image.Image, src: Image.Image, xy: tuple[int, int]) -> None:
    tmp = Image.new("RGBA", dst.size, (0, 0, 0, 0))
    tmp.paste(src, xy)
    dst.alpha_composite(tmp)


def extract(sheet: Image.Image, col: int, row: int, bg: tuple[int, int, int, int] | None = None) -> Image.Image:
    tile = Image.new("RGBA", (TILE, TILE), bg if bg else (0, 0, 0, 0))
    src = sheet.crop((col * TILE, row * TILE, (col + 1) * TILE, (row + 1) * TILE))
    if src.mode != "RGBA":
        src = src.convert("RGBA")
    tile.alpha_composite(src)
    return tile


def to_convimg(img: Image.Image) -> Image.Image:
    img = img.convert("RGBA")
    out = Image.new("RGB", img.size, TRANS[:3])
    px_in = img.load()
    px_out = out.load()
    for y in range(img.size[1]):
        for x in range(img.size[0]):
            r, g, b, a = px_in[x, y]
            if a < 128:
                px_out[x, y] = TRANS[:3]
            elif (r, g, b) == TRANS[:3]:
                px_out[x, y] = (255, 0, 129)
            else:
                px_out[x, y] = (r, g, b)
    return out


def save_sprite(img: Image.Image, name: str, scale: int = 2) -> None:
    if scale != 1:
        img = img.resize((img.width * scale, img.height * scale), Image.Resampling.NEAREST)
    to_convimg(img).save(GFX / f"{name}.png")


def create_large_ball(quarter: Image.Image) -> Image.Image:
    img = Image.new("RGBA", (16, 16), (0, 0, 0, 0))
    paste_rgba(img, quarter, (-4, -4))
    paste_rgba(img, nokia_transform(quarter, 0), (8, -4))
    paste_rgba(img, nokia_transform(quarter, 1), (-4, 8))
    paste_rgba(img, nokia_transform(quarter, 4), (8, 8))
    return img


def create_exit_image(piece: Image.Image) -> Image.Image:
    img = Image.new("RGBA", (24, 48), BG)
    draw = ImageDraw.Draw(img)
    draw.rectangle((4, 0, 19, 47), fill=java_rgb(16555422))
    draw.rectangle((6, 0, 15, 47), fill=java_rgb(14891583))
    draw.rectangle((10, 0, 13, 47), fill=java_rgb(12747918))
    paste_rgba(img, piece, (0, 0))
    paste_rgba(img, nokia_transform(piece, 0), (12, 0))
    paste_rgba(img, nokia_transform(piece, 1), (0, 12))
    paste_rgba(img, nokia_transform(piece, 2), (12, 12))
    return img


def create_spike_24(piece: Image.Image) -> Image.Image:
    img = Image.new("RGBA", (24, 24), (0, 0, 0, 0))
    paste_rgba(img, piece, (0, 0))
    paste_rgba(img, nokia_transform(piece, 0), (12, 0))
    paste_rgba(img, nokia_transform(piece, 4), (12, 12))
    paste_rgba(img, nokia_transform(piece, 1), (0, 12))
    return img


def build_tiles(sheet: Image.Image) -> list[Image.Image]:
    tiles: list[Image.Image | None] = [None] * 67
    tiles[0] = extract(sheet, 1, 0)
    tiles[1] = extract(sheet, 1, 2)
    tiles[2] = extract(sheet, 0, 3, SPIKE_DRY)
    tiles[3] = nokia_transform(tiles[2], 1)
    tiles[4] = nokia_transform(tiles[2], 3)
    tiles[5] = nokia_transform(tiles[2], 5)
    tiles[6] = extract(sheet, 0, 3, SPIKE_WET)
    tiles[7] = nokia_transform(tiles[6], 1)
    tiles[8] = nokia_transform(tiles[6], 3)
    tiles[9] = nokia_transform(tiles[6], 5)
    tiles[10] = extract(sheet, 0, 4)
    tiles[11] = extract(sheet, 3, 4)
    tiles[12] = create_exit_image(extract(sheet, 2, 3))
    tiles[14] = extract(sheet, 0, 5)
    tiles[13] = nokia_transform(tiles[14], 1)
    tiles[15] = nokia_transform(tiles[13], 0)
    tiles[16] = nokia_transform(tiles[14], 0)
    tiles[18] = extract(sheet, 1, 5)
    tiles[17] = nokia_transform(tiles[18], 1)
    tiles[19] = nokia_transform(tiles[17], 0)
    tiles[20] = nokia_transform(tiles[18], 0)
    tiles[22] = extract(sheet, 2, 5)
    tiles[21] = nokia_transform(tiles[22], 1)
    tiles[23] = nokia_transform(tiles[21], 0)
    tiles[24] = nokia_transform(tiles[22], 0)
    tiles[26] = extract(sheet, 3, 5)
    tiles[25] = nokia_transform(tiles[26], 1)
    tiles[27] = nokia_transform(tiles[25], 0)
    tiles[28] = nokia_transform(tiles[26], 0)
    tiles[29] = nokia_transform(tiles[14], 5)
    tiles[30] = nokia_transform(tiles[29], 1)
    tiles[31] = nokia_transform(tiles[29], 0)
    tiles[32] = nokia_transform(tiles[30], 0)
    tiles[33] = nokia_transform(tiles[18], 5)
    tiles[34] = nokia_transform(tiles[33], 1)
    tiles[35] = nokia_transform(tiles[33], 0)
    tiles[36] = nokia_transform(tiles[34], 0)
    tiles[37] = nokia_transform(tiles[22], 5)
    tiles[38] = nokia_transform(tiles[37], 1)
    tiles[39] = nokia_transform(tiles[37], 0)
    tiles[40] = nokia_transform(tiles[38], 0)
    tiles[41] = nokia_transform(tiles[26], 5)
    tiles[42] = nokia_transform(tiles[41], 1)
    tiles[43] = nokia_transform(tiles[41], 0)
    tiles[44] = nokia_transform(tiles[42], 0)
    tiles[45] = extract(sheet, 3, 3)
    tiles[46] = extract(sheet, 1, 3)
    tiles[47] = extract(sheet, 2, 0)
    tiles[48] = extract(sheet, 0, 1)
    tiles[49] = create_large_ball(extract(sheet, 3, 0))
    tiles[50] = extract(sheet, 3, 1)
    tiles[51] = extract(sheet, 2, 4)
    tiles[52] = extract(sheet, 3, 2)
    tiles[53] = extract(sheet, 1, 1)
    tiles[54] = extract(sheet, 2, 2)
    tiles[55] = extract(sheet, 0, 0, SPIKE_DRY)
    tiles[56] = nokia_transform(tiles[55], 3)
    tiles[57] = nokia_transform(tiles[55], 4)
    tiles[58] = nokia_transform(tiles[55], 5)
    tiles[59] = extract(sheet, 0, 0, SPIKE_WET)
    tiles[60] = nokia_transform(tiles[59], 3)
    tiles[61] = nokia_transform(tiles[59], 4)
    tiles[62] = nokia_transform(tiles[59], 5)
    tiles[63] = extract(sheet, 0, 2)
    tiles[64] = nokia_transform(tiles[63], 3)
    tiles[65] = nokia_transform(tiles[63], 4)
    tiles[66] = nokia_transform(tiles[63], 5)
    return tiles  # type: ignore[return-value]


def write_convimg(names: list[str]) -> None:
    lines = [
        "palettes:",
        "  - name: global_palette",
        "    fixed-entries:",
        "      - color: {index: 0, r: 255, g: 0, b: 128}",
        f"      - color: {{index: 1, r: {BG[0]}, g: {BG[1]}, b: {BG[2]}}}",
        f"      - color: {{index: 2, r: {WATER[0]}, g: {WATER[1]}, b: {WATER[2]}}}",
        "      - color: {index: 3, r: 8, g: 83, b: 170}",
        "      - color: {index: 4, r: 255, g: 152, b: 19}",
        "      - color: {index: 5, r: 255, g: 255, b: 254}",
        "      - color: {index: 6, r: 0, g: 0, b: 0}",
        "    images: automatic",
        "",
        "converts:",
        "  - name: sprites",
        "    palette: global_palette",
        "    transparent-color-index: 0",
        "    images:",
    ]
    for name in names:
        lines.append(f"      - {name}.png")
    lines += [
        "",
        "outputs:",
        "  - type: appvar",
        "    name: BNCEGFX",
        "    include-file: gfx.h",
        "    source-format: c",
        "    source-init: true",
        "    archived: true",
        "    palettes:",
        "      - global_palette",
        "    converts:",
        "      - sprites",
        "",
    ]
    (GFX / "convimg.yaml").write_text("\n".join(lines), encoding="utf-8")


def parse_lang(path: Path) -> list[str]:
    data = path.read_bytes()
    strings: list[str] = []
    i = 0
    while True:
        try:
            pos = i * 2
            if pos + 2 > len(data):
                break
            offset = struct.unpack_from(">h", data, pos)[0]
            if offset < 0 or offset + 2 > len(data):
                break
            length = struct.unpack_from(">H", data, offset)[0]
            raw = data[offset + 2 : offset + 2 + length]
            strings.append(raw.decode("utf-8"))
            i += 1
        except Exception:
            break
    return strings


def c_string(s: str) -> str:
    s = (
        s.replace("\u2018", "'")
        .replace("\u2019", "'")
        .replace("\u201c", '"')
        .replace("\u201d", '"')
        .replace("\u2013", "-")
        .replace("\u2014", "-")
    )
    return '"' + s.replace("\\", "\\\\").replace('"', '\\"').replace("\n", "\\n") + '"'


def parse_levels() -> tuple[list[dict], int, int, int]:
    levels = []
    max_w = max_h = max_mo = 0
    for n in range(1, 12):
        path = RES / "levels" / f"J2MElvl.{n:03d}"
        data = path.read_bytes()
        p = 0

        def rd() -> int:
            nonlocal p
            v = data[p]
            p += 1
            return v

        start_col, start_row, start_size = rd(), rd(), rd()
        exit_x, exit_y = rd(), rd()
        rings = rd()
        width, height = rd(), rd()
        tiles = [rd() for _ in range(width * height)]
        nmo = rd()
        movers = [rd() for _ in range(nmo * 8)]
        max_w = max(max_w, width)
        max_h = max(max_h, height)
        max_mo = max(max_mo, nmo)
        levels.append(
            {
                "start_col": start_col,
                "start_row": start_row,
                "start_size": 12 if start_size == 0 else 16,
                "exit_x": exit_x,
                "exit_y": exit_y,
                "rings": rings,
                "width": width,
                "height": height,
                "tiles": tiles,
                "nmo": nmo,
                "movers": movers,
            }
        )
        print(f"level {n:02d}: {width}x{height} rings={rings} movers={nmo} start=({start_col},{start_row}) size={12 if start_size==0 else 16}")
    return levels, max_w, max_h, max_mo


def convbin_path() -> Path:
    found = shutil.which("convbin")
    if found:
        return Path(found)
    exe = ROOT / "CEdev" / "bin" / "convbin.exe"
    if exe.exists():
        return exe
    raise FileNotFoundError("convbin not found")


def zx7_compress(data: bytes) -> bytes:
    convbin = convbin_path()
    with tempfile.TemporaryDirectory() as td:
        inp = Path(td) / "in.bin"
        outp = Path(td) / "out.zx7"
        inp.write_bytes(data)
        subprocess.check_call(
            [str(convbin), "-j", "bin", "-k", "bin", "-c", "zx7", "-i", str(inp), "-o", str(outp)],
            stdout=subprocess.DEVNULL,
        )
        return outp.read_bytes()


def write_levels(levels: list[dict], max_w: int, max_h: int, max_mo: int) -> None:
    count = len(levels)
    header_size = 4 + 1 + 1 + 2 * count
    blobs: list[bytes] = []
    for i, lvl in enumerate(levels):
        tiles = bytes(lvl["tiles"])
        packed = zx7_compress(tiles)
        blobs.append(
            bytes(
                [
                    lvl["start_col"],
                    lvl["start_row"],
                    lvl["start_size"],
                    lvl["exit_x"],
                    lvl["exit_y"],
                    lvl["rings"],
                    lvl["width"],
                    lvl["height"],
                    lvl["nmo"],
                ]
            )
            + struct.pack("<H", len(packed))
            + packed
            + bytes(lvl["movers"])
        )
        print(
            f"  level {i + 1:02d} tiles {len(tiles)} -> zx7 {len(packed)}"
            f" ({100 * len(packed) / max(len(tiles), 1):.0f}%)"
        )
    data = bytearray(b"BNCL")
    data.append(2)
    data.append(count)
    pos = header_size
    for blob in blobs:
        data += struct.pack("<H", pos)
        pos += len(blob)
    for blob in blobs:
        data += blob
    (SRC / "levels.bin").write_bytes(data)
    old_c = SRC / "levels.c"
    if old_c.exists():
        old_c.unlink()
    (SRC / "level_meta.h").write_text(
        f"#ifndef LEVEL_META_H\n#define LEVEL_META_H\n"
        f"#define MAX_MAP_W {max_w}\n#define MAX_MAP_H {max_h}\n#define MAX_MOVERS {max(1, max_mo)}\n"
        f"#endif\n",
        encoding="utf-8",
    )
    print(f"levels.bin {len(data)} bytes (zx7), max tilemap {max_w}x{max_h} ({max_w * max_h * 2} bytes)")


def write_strings(strings: list[str]) -> None:
    # Pad/truncate to the 21 known IDs.
    while len(strings) < 21:
        strings.append("?")
    names = [
        "STR_INSTR_1",
        "STR_INSTR_2",
        "STR_INSTR_3",
        "STR_INSTR_4",
        "STR_INSTR_5",
        "STR_INSTR_6",
        "STR_BACK",
        "STR_CONGRATS",
        "STR_CONTINUE",
        "STR_EXIT",
        "STR_GAME_NAME",
        "STR_GAME_OVER",
        "STR_HIGH_SCORES",
        "STR_INSTRUCTIONS",
        "STR_LEVEL",
        "STR_LEVEL_COMPLETED",
        "STR_NEW_GAME",
        "STR_NEW_HIGH_SCORE",
        "STR_NEXT",
        "STR_OK",
        "STR_PAUSE",
    ]
    lines = ['#include "bounce.h"', "", "const char *const g_strings[STR_COUNT] = {"]
    for i, s in enumerate(strings[:21]):
        lines.append(f"    {c_string(s)}, /* {names[i]} */")
    lines.append("};")
    lines.append("")
    (SRC / "strings.c").write_text("\n".join(lines) + "\n", encoding="utf-8")
    print("locale strings:")
    for i, s in enumerate(strings[:21]):
        print(f"  {i:02d}: {s}")


def clean_generated_gfx() -> None:
    for pat in ("*.c", "*.h", "*.lst", "*.8xv", "*.out"):
        for path in GFX.glob(pat):
            path.unlink()


# Must match apply_tile_xf() in tiles.c.
# 0=copy  1=rot90 CCW  2=rot180  3=rot270 CW  4=flipH  5=flipV
# 6=flipH+rot90  7=flipV+rot90  (remaining square dihedral)
TILE_XF_NONE = 0
TILE_XF_ROT90 = 1
TILE_XF_ROT180 = 2
TILE_XF_ROT270 = 3
TILE_XF_FLIPH = 4
TILE_XF_FLIPV = 5
TILE_XF_FLIPH_ROT90 = 6
TILE_XF_FLIPV_ROT90 = 7


def tile_pixels(img: Image.Image) -> bytes:
    return to_convimg(img).tobytes()


def apply_tile_xf(img: Image.Image, xf: int) -> Image.Image:
    if xf == TILE_XF_ROT90:
        return nokia_transform(img, 3)
    if xf == TILE_XF_ROT180:
        return nokia_transform(img, 4)
    if xf == TILE_XF_ROT270:
        return nokia_transform(img, 5)
    if xf == TILE_XF_FLIPH:
        return nokia_transform(img, 0)
    if xf == TILE_XF_FLIPV:
        return nokia_transform(img, 1)
    if xf == TILE_XF_FLIPH_ROT90:
        return nokia_transform(nokia_transform(img, 0), 3)
    if xf == TILE_XF_FLIPV_ROT90:
        return nokia_transform(nokia_transform(img, 1), 3)
    return img


def find_tile_aliases(tiles: list[Image.Image | None]) -> tuple[list[int], list[int], list[int]]:
    """Return (unique indices, base[i], xf[i]) using the first unique match."""
    unique: list[int] = []
    unique_keys: list[tuple[int, int, bytes]] = []
    bases = [0] * len(tiles)
    xfs = [TILE_XF_NONE] * len(tiles)
    xf_order = (
        TILE_XF_NONE,
        TILE_XF_ROT90,
        TILE_XF_ROT180,
        TILE_XF_ROT270,
        TILE_XF_FLIPH,
        TILE_XF_FLIPV,
        TILE_XF_FLIPH_ROT90,
        TILE_XF_FLIPV_ROT90,
    )
    need_square = (
        TILE_XF_ROT90,
        TILE_XF_ROT270,
        TILE_XF_FLIPH_ROT90,
        TILE_XF_FLIPV_ROT90,
    )

    for i, tile in enumerate(tiles):
        if tile is None:
            continue
        w, h = tile.size
        key = tile_pixels(tile)
        found = False
        for u_idx, (uw, uh, uk) in enumerate(unique_keys):
            u = unique[u_idx]
            src = tiles[u]
            for xf in xf_order:
                if xf in need_square and (uw != uh or w != h or uw != w):
                    continue
                if xf == TILE_XF_NONE:
                    if (uw, uh) != (w, h) or uk != key:
                        continue
                    match = True
                else:
                    cand = apply_tile_xf(src, xf)
                    match = cand.size == tile.size and tile_pixels(cand) == key
                if match:
                    bases[i] = u
                    xfs[i] = xf
                    found = True
                    print(f"  tile_{i:02d} <- tile_{u:02d} xf={xf}")
                    break
            if found:
                break
        if not found:
            unique.append(i)
            unique_keys.append((w, h, key))
            bases[i] = i
            xfs[i] = TILE_XF_NONE

    return unique, bases, xfs


def write_tile_images_inc(unique: list[int], bases: list[int], xfs: list[int], ntiles: int) -> None:
    lines = [
        "/* Auto-generated; unique AppVar sprites, rest rotated/flipped in tiles_init(). */",
        "static gfx_sprite_t *tile_images[MAX_TILE_IMAGES];",
        "static const uint8_t tile_base[MAX_TILE_IMAGES] = {",
    ]
    lines.append("    " + ", ".join(str(bases[i]) for i in range(ntiles)) + ",")
    lines += [
        "};",
        "static const uint8_t tile_xf[MAX_TILE_IMAGES] = {",
    ]
    lines.append("    " + ", ".join(str(xfs[i]) for i in range(ntiles)) + ",")
    lines += [
        "};",
        "",
        "static void load_tile_images(void)",
        "{",
    ]
    for i in unique:
        lines.append(f"    tile_images[{i}] = tile_{i:02d};")
    lines.append("}")
    lines.append("")
    (SRC / "tile_images.inc").write_text("\n".join(lines), encoding="utf-8")


def load_tiles_from_gfx() -> list[Image.Image | None] | None:
    tiles: list[Image.Image | None] = [None] * 67
    for i in range(67):
        path = GFX / f"tile_{i:02d}.png"
        if not path.exists():
            return None
        tiles[i] = Image.open(path).convert("RGBA")
    return tiles


def extra_gfx_names() -> list[str]:
    names = []
    for name in ("ui_life", "ui_ring", "spike_24"):
        if (GFX / f"{name}.png").exists():
            names.append(name)
    return names


def emit_unique_gfx(unique: list[int], tiles: list[Image.Image | None], rewrite_pngs: bool) -> list[str]:
    names: list[str] = []
    for i in unique:
        name = f"tile_{i:02d}"
        if rewrite_pngs:
            save_sprite(tiles[i], name, scale=1)
        names.append(name)

    keep_tiles = {f"tile_{i:02d}.png" for i in unique}
    for path in GFX.glob("tile_*.png"):
        if path.name not in keep_tiles:
            path.unlink()
    return names


def main() -> None:
    GFX.mkdir(parents=True, exist_ok=True)
    existing = load_tiles_from_gfx()
    if existing is not None:
        tiles = existing
        rewrite_pngs = False
        extras = extra_gfx_names()
        if not extras:
            extras = ["ui_life", "ui_ring", "spike_24"]
            rewrite_pngs = True
    else:
        tiles = None
        rewrite_pngs = True
        extras = ["ui_life", "ui_ring", "spike_24"]

    if rewrite_pngs or tiles is None:
        clean_generated_gfx()
        sheet = Image.open(RES / "icons" / "objects_nm.png").convert("RGBA")
        tiles = build_tiles(sheet)
        unique, bases, xfs = find_tile_aliases(tiles)
        names = emit_unique_gfx(unique, tiles, True)
        ui_life = extract(sheet, 2, 1)
        ui_ring = extract(sheet, 1, 4)
        save_sprite(ui_life, "ui_life", scale=2)
        save_sprite(ui_ring, "ui_ring", scale=2)
        save_sprite(create_spike_24(tiles[46]), "spike_24", scale=1)
        icon = Image.open(RES / "icons" / "icon.png").convert("RGBA").resize((16, 16), Image.Resampling.NEAREST)
        to_convimg(icon).save(ROOT / "icon.png")
        names += extras
        write_convimg(names)
        write_tile_images_inc(unique, bases, xfs, 67)
        levels, max_w, max_h, max_mo = parse_levels()
        write_levels(levels, max_w, max_h, max_mo)
        write_strings(parse_lang(RES / "lang.xx"))
        print(f"unique tiles {len(unique)}/{sum(1 for t in tiles if t is not None)}")
        print(f"max tilemap {max_w}x{max_h}, movers {max_mo}")
        print("wrote 1x sprites, levels.bin, strings.c")
        return

    unique, bases, xfs = find_tile_aliases(tiles)
    names = emit_unique_gfx(unique, tiles, False)
    names += extras
    write_convimg(names)
    write_tile_images_inc(unique, bases, xfs, 67)
    levels, max_w, max_h, max_mo = parse_levels()
    write_levels(levels, max_w, max_h, max_mo)
    print(f"unique tiles {len(unique)}/{sum(1 for t in tiles if t is not None)}")
    print(f"max tilemap {max_w}x{max_h}, movers {max_mo}")
    print("kept existing unique tile PNGs; aliases rotated at runtime")


if __name__ == "__main__":
    if len(sys.argv) > 1 and sys.argv[1] == "--levels":
        levels, max_w, max_h, max_mo = parse_levels()
        write_levels(levels, max_w, max_h, max_mo)
    else:
        main()
