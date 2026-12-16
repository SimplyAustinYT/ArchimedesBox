# Usage: pip install cairocffi pillow && python3 tools/make_icon.py assets && cp assets/archimedesbox.ico src/
"""Generates the Archimedes' Box icon and logo: Archimedes' Stomachion, the
14-piece square puzzle the Romans called loculus Archimedius, "Archimedes'
box". The pieces are the historical ones, with every corner on a 12x12 grid
and areas 3, 3, 6, 6, 6, 6, 9, 12, 12, 12, 12, 12, 21 and 24 (the Arabic
manuscript's construction; see docs/RESEARCH.md). Turned a quarter
clockwise, and drawn with no background or frame.
Outputs SVG (source of truth), PNGs and a multi-size Windows ICO."""
import sys, io
import cairocffi as cairo
from PIL import Image

out = sys.argv[1]

# The pieces on the 12x12 grid, y up (as published with the construction)
PIECES = [
    [(0, 12), (2, 10), (12, 12)], [(2, 10), (4, 8), (12, 12)], [(0, 12), (0, 6), (4, 8)],
    [(0, 6), (6, 6), (4, 8)], [(0, 6), (6, 3), (8, 4), (6, 6)], [(0, 6), (0, 0), (4, 0), (6, 3)],
    [(4, 0), (6, 0), (6, 3)], [(6, 3), (6, 0), (12, 0)], [(6, 3), (12, 0), (8, 4)],
    [(8, 4), (12, 0), (12, 6)], [(6, 6), (8, 4), (12, 6)],
    [(12, 9), (6, 9), (4, 8), (6, 6), (12, 6)], [(6, 9), (12, 9), (8, 10)], [(8, 10), (12, 9), (12, 12)],
]
PALETTE = ["#C8553D", "#F2A541", "#5B8E7D", "#E8D5B5", "#2E5266", "#D98E04", "#8C4A2F",
           "#F4E1C1", "#3F7CAC", "#B5651D", "#E9C46A", "#6E9887", "#E07A5F", "#264653"]
LINE = "#1B2430"


def area(p):
    return abs(sum(p[i][0] * p[(i + 1) % len(p)][1] - p[(i + 1) % len(p)][0] * p[i][1] for i in range(len(p)))) / 2


assert len(PIECES) == 14 and sum(area(p) for p in PIECES) == 144
assert sorted(area(p) for p in PIECES) == [3, 3, 6, 6, 6, 6, 9, 12, 12, 12, 12, 12, 21, 24]


def coords(p):
    """Screen coordinates (y down), turned a quarter clockwise"""
    return [(y, x) for x, y in p]  # (x, 12 - y) turned clockwise is (12 - (12 - y), x)


# --- SVG source (a hair of margin so the outline isn't cut off)
M = 0.2
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="{-M} {-M} {12 + 2 * M} {12 + 2 * M}">',
       f'<g stroke="{LINE}" stroke-width="0.18" stroke-linejoin="round">']
for i, p in enumerate(PIECES):
    pts = " ".join(f"{x:g},{y:g}" for x, y in coords(p))
    svg.append(f'<polygon points="{pts}" fill="{PALETTE[i]}"/>')
svg.append('</g></svg>')
open(f"{out}/archimedesbox-icon.svg", "w").write("\n".join(svg) + "\n")


def render(size):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surf)
    line = max(0.18, 1.0 / (size / 12.4))  # at least a pixel, so pieces stay apart when small
    s = size / (12 + line)
    ctx.translate(line / 2 * s, line / 2 * s)
    ctx.scale(s, s)
    for i, p in enumerate(PIECES):
        pts = coords(p)
        ctx.move_to(*pts[0])
        for pt in pts[1:]:
            ctx.line_to(*pt)
        ctx.close_path()
        ctx.set_source_rgb(*[int(PALETTE[i][j:j + 2], 16) / 255 for j in (1, 3, 5)])
        ctx.fill_preserve()
        ctx.set_source_rgb(*[int(LINE[j:j + 2], 16) / 255 for j in (1, 3, 5)])
        ctx.set_line_width(line)
        ctx.set_line_join(cairo.LINE_JOIN_ROUND)
        ctx.stroke()
    buf = io.BytesIO()
    surf.write_to_png(buf)
    buf.seek(0)
    return Image.open(buf).convert("RGBA")


sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = {sz: render(sz) for sz in sizes}
render(512).save(f"{out}/archimedesbox-512.png")
imgs[256].save(f"{out}/archimedesbox-256.png")
imgs[256].save(f"{out}/archimedesbox.ico", sizes=[(s, s) for s in sizes],
               append_images=[imgs[s] for s in sizes[:-1]])
print("pieces:", sorted(area(p) for p in PIECES))
