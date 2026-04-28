#!/usr/bin/env python3
"""Generate PWA icons for the Aseprite web app.

Produces five files in ./icons/:
    icon-192.png              192x192
    icon-512.png              512x512
    icon-maskable-512.png     512x512 with ~12% safe-area padding
    apple-touch-icon.png      180x180
    favicon.svg               vector (written by hand below)

Design: chunky pixel-art capital 'A' on a dark background, in the
blue accent color used by the web UI.
Run: python3 gen_icons.py  (from /Users/michalbilinski/aseprite/web/)
"""

from __future__ import annotations

import os
from PIL import Image, ImageDraw

BG = (26, 26, 26)        # #1a1a1a - matches manifest background_color
ACCENT = (93, 168, 255)  # #5da8ff - matches --accent in index.html

# 8x8 pixel-art 'A'. 1 = accent, 0 = background.
GLYPH = [
    "..####..",
    ".######.",
    "##....##",
    "##....##",
    "########",
    "##....##",
    "##....##",
    "##....##",
]

GRID_COLS = len(GLYPH[0])  # 8
GRID_ROWS = len(GLYPH)     # 8


def draw_glyph(img: Image.Image, origin_x: int, origin_y: int, cell: int) -> None:
    """Paint the 'A' onto img starting at (origin_x, origin_y) with cell size."""
    draw = ImageDraw.Draw(img)
    for row, line in enumerate(GLYPH):
        for col, ch in enumerate(line):
            if ch != "#":
                continue
            x0 = origin_x + col * cell
            y0 = origin_y + row * cell
            x1 = x0 + cell - 1
            y1 = y0 + cell - 1
            draw.rectangle((x0, y0, x1, y1), fill=ACCENT)


def render_icon(size: int, safe_area_ratio: float = 1.0) -> Image.Image:
    """Render a square icon.

    safe_area_ratio: fraction of the canvas edge the glyph may occupy.
    1.0 = fill to ~94% of canvas (one cell of dark padding).
    For maskable icons use ~0.76 so ~12% padding sits on every side.
    """
    img = Image.new("RGB", (size, size), BG)

    # Glyph fits in an 8x8 grid; we allocate a 10x10 grid so there's
    # one cell of breathing room on each side at safe_area_ratio=1.0.
    outer_grid = 10
    outer_cell = (size * safe_area_ratio) / outer_grid
    # Use integer cell to keep pixels crisp; recompute true side.
    cell = max(1, int(outer_cell))
    glyph_side = cell * GRID_COLS
    origin = (size - glyph_side) // 2
    draw_glyph(img, origin, origin, cell)
    return img


def write_png(path: str, img: Image.Image) -> None:
    img.save(path, "PNG", optimize=True)
    print(f"wrote {path} ({img.size[0]}x{img.size[1]})")


def write_favicon_svg(path: str) -> None:
    """Hand-written SVG mirroring the pixel grid."""
    cell = 10  # viewBox units per pixel
    pad = 10   # one cell of padding on each side -> 100x100 viewBox
    side = GRID_COLS * cell + pad * 2
    rects: list[str] = []
    for row, line in enumerate(GLYPH):
        for col, ch in enumerate(line):
            if ch != "#":
                continue
            x = pad + col * cell
            y = pad + row * cell
            rects.append(f'  <rect x="{x}" y="{y}" width="{cell}" height="{cell}"/>')
    svg = (
        f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {side} {side}" '
        f'shape-rendering="crispEdges">\n'
        f'  <rect width="{side}" height="{side}" fill="#1a1a1a"/>\n'
        f'  <g fill="#5da8ff">\n'
        + "\n".join(rects)
        + "\n  </g>\n</svg>\n"
    )
    with open(path, "w", encoding="utf-8") as fh:
        fh.write(svg)
    print(f"wrote {path} ({side}x{side} viewBox)")


def main() -> None:
    here = os.path.dirname(os.path.abspath(__file__))
    out_dir = os.path.join(here, "icons")
    os.makedirs(out_dir, exist_ok=True)

    write_png(os.path.join(out_dir, "icon-192.png"), render_icon(192))
    write_png(os.path.join(out_dir, "icon-512.png"), render_icon(512))
    # Maskable: leave ~12% padding on each side => glyph occupies ~76%.
    write_png(
        os.path.join(out_dir, "icon-maskable-512.png"),
        render_icon(512, safe_area_ratio=0.76),
    )
    write_png(os.path.join(out_dir, "apple-touch-icon.png"), render_icon(180))
    write_favicon_svg(os.path.join(out_dir, "favicon.svg"))


if __name__ == "__main__":
    main()
