#!/usr/bin/env python3
"""Bake the Inter-based fonts for the HS-02 modern colour screens.

Output: source/Core/Threads/UI/drawing/color_160x80/Hs02ModernFont.hpp

Four faces, each stored as 2 bits per pixel (0 = empty, 1 = anti-alias edge, 3 = solid):
  * hero  - InterDisplay Bold, digits for the big temperature readout
  * value - Inter SemiBold, numbers + units (watts, target temperature)
  * label - Inter Medium, every character used in Hs02UiStrings.hpp (status pill, hints)
  * menu  - Inter Medium, same characters, menu rows and dialogs

Hero is big enough for plain rendering: solid pixels come from the monochrome rasteriser and
edge pixels are the extra ones the anti-aliased render covers noticeably. The drawing code
paints edges in a dimmer colour of the same band palette.

The small faces are rendered with FreeType's auto-hinter and no edge pixels. The Inter files
carry no usable hints for these sizes, so without it stems land between pixels and come out
1 px wide in one letter and 2 px in the next. The auto-hinter snaps every stem to the grid.
Curves, diagonals and dense letters still clot that way, so those are drawn by hand in
small_glyphs.txt, which takes precedence over the font file (drawing rules are in there).

Requires freetype-py. Usage:  python3 tools/hs02-ui-fonts/gen_modern_font.py
"""
import re
import sys
from pathlib import Path

import freetype

ROOT = Path(__file__).resolve().parents[2]
FONT_DIR = Path(__file__).resolve().parent / "fonts"
UI_DIR = ROOT / "source/Core/Threads/UI/drawing/color_160x80"
STRINGS = UI_DIR / "Hs02UiStrings.hpp"
HAND_DRAWN = Path(__file__).resolve().parent / "small_glyphs.txt"
OUT = UI_DIR / "Hs02ModernFont.hpp"

EDGE_THRESHOLD = 90  # anti-aliased coverage (0..255) that still earns an edge pixel


def ui_strings_charset() -> str:
    text = STRINGS.read_text(encoding="utf-8")
    chars = set()
    for literal in re.findall(r'"((?:[^"\\]|\\.)*)"', text):
        chars.update(literal)
    chars.update("0123456789.:% v°/+-")
    return "".join(sorted(chars))


FACES = [
    # name, font file, pixel size, characters, grid-fit (auto-hinted, no edge pixels)
    ("Hero", "InterDisplay-Bold.otf", 36, "0123456789-ABHS", False),  # digits + model name "HS-02A/B"
    ("Value", "Inter-SemiBold.otf", 15, "0123456789.-:%°ВтWV ", True),
    ("Label", "Inter-Medium.otf", 10, None, True),  # filled from the UI strings
    ("Menu", "Inter-Medium.otf", 12, None, True),  # menu rows, filled from the UI strings
]


def load_bitmap(face, ch: str, flags: int):
    """Renders one glyph; returns (advance, {(x, y): coverage}) with y counted up from the baseline."""
    face.load_char(ch, freetype.FT_LOAD_RENDER | flags)
    slot, bm = face.glyph, face.glyph.bitmap
    mono = bm.pixel_mode == freetype.FT_PIXEL_MODE_MONO
    pixels = {}
    for y in range(bm.rows):
        for x in range(bm.width):
            if mono:
                v = 255 if bm.buffer[y * bm.pitch + x // 8] >> (7 - x % 8) & 1 else 0
            else:
                v = bm.buffer[y * bm.pitch + x]
            if v:
                pixels[(slot.bitmap_left + x, slot.bitmap_top - y)] = v
    return (slot.advance.x + 32) >> 6, pixels


def load_hand_drawn():
    """Parses small_glyphs.txt into {face: {char: (advance, {(x, y): 3})}}, y as in load_bitmap()."""
    faces, blocks = {}, []
    for number, line in enumerate(HAND_DRAWN.read_text(encoding="utf-8").splitlines(), 1):
        if not line or line.startswith(";"):
            continue
        if line.startswith("["):
            glyphs = faces.setdefault(line.strip("[]"), {})
        elif line.startswith("= "):
            chars, *options = line[2:].split()
            blocks.append((glyphs, chars, dict(o.split("=") for o in options), []))
        elif set(line) <= {"#", "."}:
            blocks[-1][3].append(line)
        else:
            raise SystemExit(f"{HAND_DRAWN.name}:{number}: cannot parse {line!r}")
    for glyphs, chars, options, rows in blocks:
        if len({len(row) for row in rows}) != 1:
            raise SystemExit(f"{HAND_DRAWN.name}: rows of {chars!r} differ in width")
        left, below = int(options.get("x", 1)), int(options.get("below", 0))
        advance = int(options.get("adv", left + len(rows[0]) + 1))
        top = len(rows) - below
        px = {(left + x, top - y): 3 for y, row in enumerate(rows) for x, c in enumerate(row) if c == "#"}
        for ch in chars:
            if ch in glyphs:
                raise SystemExit(f"{HAND_DRAWN.name}: {ch!r} is drawn twice in one face")
            glyphs[ch] = (advance, px)
    return faces


def render_face(font_file: str, size: int, charset: str, fitted: bool, drawn: dict):
    face = freetype.Face(str(FONT_DIR / font_file))
    face.set_pixel_sizes(0, size)
    glyphs = []
    for ch in charset:
        if ch in drawn:
            glyphs.append((ch, *drawn[ch]))
            continue
        if not face.get_char_index(ch):
            raise SystemExit(f"{font_file} has no glyph for {ch!r}")
        hinting = freetype.FT_LOAD_FORCE_AUTOHINT if fitted else 0
        advance, solid = load_bitmap(face, ch, freetype.FT_LOAD_TARGET_MONO | hinting)
        px = {}
        if not fitted:
            _, aa = load_bitmap(face, ch, freetype.FT_LOAD_TARGET_NORMAL)
            px = {pos: 1 for pos, v in aa.items() if v >= EDGE_THRESHOLD}
        px.update({pos: 3 for pos in solid})
        glyphs.append((ch, advance, px))
    baseline = max(y for _, _, px in glyphs for _, y in px)
    height = baseline - min(y for _, _, px in glyphs for _, y in px) + 1
    out = []
    for ch, advance, px in glyphs:
        xs = [x for x, _ in px]
        x0, width = (min(xs), max(xs) - min(xs) + 1) if xs else (0, 0)  # zero-width (space)
        bitmap = [[px.get((x0 + x, baseline - y), 0) for x in range(width)] for y in range(height)]
        out.append((ch, advance, width, x0, bitmap))
    return height, baseline, out


def pack(bitmap, width):
    data = []
    for row in bitmap:
        for i in range(0, width, 4):
            b = 0
            for k in range(4):
                if i + k < width:
                    b |= (row[i + k] & 3) << (k * 2)
            data.append(b)
    return data


def main():
    label_chars = ui_strings_charset()
    lines = [
        "#pragma once",
        "// GENERATED by tools/hs02-ui-fonts/gen_modern_font.py -- do not edit by hand.",
        "// Inter (c) The Inter Project Authors, SIL Open Font License 1.1 (tools/hs02-ui-fonts/OFL.txt).",
        "// 2bpp glyphs, row-major, 4 px per byte (LSB first): 0 empty, 1 edge, 3 solid.",
        "#include <stdint.h>",
        "",
        "namespace Hs02ModernFont {",
        "struct Glyph {",
        "  uint16_t code;    // Unicode code point",
        "  uint8_t  advance; // pen advance in px",
        "  uint8_t  width;   // bitmap width in px",
        "  int8_t   xOffset; // bitmap x relative to the pen",
        "  uint16_t offset;  // byte offset into the face's data",
        "};",
        "struct Face {",
        "  uint8_t      height;   // bitmap rows (shared by every glyph)",
        "  uint8_t      baseline; // rows from the top of the bitmap to the baseline",
        "  uint8_t      count;",
        "  const Glyph *glyphs; // sorted by code",
        "  const uint8_t *data;",
        "};",
        "",
    ]
    hand_drawn = load_hand_drawn()
    total = 0
    for name, font_file, size, charset, fitted in FACES:
        chars = charset if charset is not None else label_chars
        chars = "".join(sorted(set(chars), key=ord))
        height, baseline, glyphs = render_face(font_file, size, chars, fitted, hand_drawn.get(name, {}))
        data, table = [], []
        for ch, advance, width, xoff, bitmap in glyphs:
            table.append((ord(ch), advance, width, xoff, len(data)))
            data += pack(bitmap, width)
        total += len(data) + len(table) * 8
        lines.append(f"// {name}: {font_file} @ {size}px, {len(glyphs)} glyphs, {len(data)} bytes")
        lines.append(f"constexpr uint8_t k{name}Data[] = {{")
        for i in range(0, len(data), 24):
            lines.append("  " + ",".join(f"0x{b:02X}" for b in data[i : i + 24]) + ",")
        lines.append("};")
        lines.append(f"constexpr Glyph k{name}Glyphs[] = {{")
        for code, advance, width, xoff, off in table:
            shown = chr(code) if code > 32 else " "
            lines.append(f"  {{0x{code:04X}, {advance}, {width}, {xoff}, {off}}}, // {shown}")
        lines.append("};")
        lines.append(f"constexpr Face k{name} = {{{height}, {baseline}, {len(table)}, k{name}Glyphs, k{name}Data}};")
        lines.append("")
    lines.append("} // namespace Hs02ModernFont")
    OUT.write_text("\n".join(lines) + "\n", encoding="utf-8")
    print(f"wrote {OUT.relative_to(ROOT)} (~{total} bytes of flash), label charset: {label_chars!r}")


if __name__ == "__main__":
    sys.exit(main())
