# Usage: pip install shapely cairocffi pillow && python3 tools/make_icon.py assets && cp assets/archimedesbox.ico src/
"""Generates the Archimedes' Box icon: a 14-piece dissection of a square on a
12x12 lattice, in the spirit of Archimedes' Stomachion ("Archimedes' box").
Outputs SVG (source of truth), PNGs and a multi-size Windows ICO."""
import sys, io, math
from shapely.geometry import LineString, box
from shapely.ops import polygonize, unary_union
import cairocffi as cairo
from PIL import Image

out = sys.argv[1]
segs = [((6,0),(6,12)),((0,12),(6,0)),((0,0),(4,4)),((0,6),(3,6)),((4,4),(6,6)),
        ((6,12),(12,0)),((6,0),(9,6)),((12,12),(9,6)),((6,6),(12,6)),((8,8),(12,12)),
        ((6,12),(3,6)),((9,0),(9,6))]
polys = list(polygonize(unary_union([LineString(s) for s in segs] + [box(0,0,12,12).exterior])))
assert len(polys) == 14, len(polys)
assert abs(sum(p.area for p in polys) - 144) < 1e-9
# Sort pieces top-to-bottom, left-to-right for stable colouring
polys.sort(key=lambda p: (-round(p.centroid.y), round(p.centroid.x)))
palette = ["#C8553D", "#F2A541", "#E8D5B5", "#5B8E7D", "#2E5266", "#D98E04",
           "#8C4A2F", "#F4E1C1", "#3F7CAC", "#B5651D", "#6E9887", "#E07A5F",
           "#264653", "#E9C46A"]

BG = "#1B2430"
def coords(p):
    return [(x, 12 - y) for x, y in list(p.exterior.coords)[:-1]]  # y down

# --- SVG source
pad, cell = 2.2, 1.0
W = 12 + 2 * pad
svg = [f'<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 {W} {W}">',
       f'<rect width="{W}" height="{W}" rx="2.6" fill="{BG}"/>',
       f'<g transform="translate({pad},{pad})" stroke="{BG}" stroke-width="0.32" stroke-linejoin="round">']
for i, p in enumerate(polys):
    pts = " ".join(f"{x:g},{y:g}" for x, y in coords(p))
    svg.append(f'<polygon points="{pts}" fill="{palette[i]}"/>')
svg.append('</g></svg>')
open(f"{out}/archimedesbox-icon.svg", "w").write("\n".join(svg) + "\n")

def render(size):
    surf = cairo.ImageSurface(cairo.FORMAT_ARGB32, size, size)
    ctx = cairo.Context(surf)
    s = size / W
    r = 2.6 * s
    ctx.new_sub_path()
    for cx, cy, a in ((size - r, r, -90), (size - r, size - r, 0), (r, size - r, 90), (r, r, 180)):
        ctx.arc(cx, cy, r, math.radians(a), math.radians(a + 90))
    ctx.close_path()
    ctx.set_source_rgb(*[int(BG[i:i+2], 16) / 255 for i in (1, 3, 5)])
    ctx.fill()
    ctx.translate(pad * s, pad * s); ctx.scale(s, s)
    gap = max(0.32, 1.1 / s)  # keep piece gaps visible at small sizes
    for i, p in enumerate(polys):
        pts = coords(p)
        ctx.move_to(*pts[0])
        for pt in pts[1:]: ctx.line_to(*pt)
        ctx.close_path()
        ctx.set_source_rgb(*[int(palette[i][j:j+2], 16) / 255 for j in (1, 3, 5)])
        ctx.fill_preserve()
        ctx.set_source_rgb(*[int(BG[j:j+2], 16) / 255 for j in (1, 3, 5)])
        ctx.set_line_width(gap); ctx.set_line_join(cairo.LINE_JOIN_ROUND)
        ctx.stroke()
    buf = io.BytesIO(); surf.write_to_png(buf); buf.seek(0)
    return Image.open(buf).convert("RGBA")

sizes = [16, 24, 32, 48, 64, 128, 256]
imgs = {sz: render(sz) for sz in sizes}
render(512).save(f"{out}/archimedesbox-512.png")
imgs[256].save(f"{out}/archimedesbox-256.png")
imgs[256].save(f"{out}/archimedesbox.ico", sizes=[(s, s) for s in sizes],
               append_images=[imgs[s] for s in sizes[:-1]])
print("pieces:", sorted(round(p.area, 1) for p in polys))
