#!/usr/bin/env python3
# Digger Remastered - Xbox 360 port. GPL-2.0-or-later (see COPYING).
# Exports the built-in (VGA) graphics to PNG files: the starting point for art mods.
#
#   python3 tools/export_assets.py [--scale N] [--out DIR]
#
# --scale N  : PNG pixels per original screen pixel of the 640x400 grid (default 2).
#              Sprite PNG size = (8*w*N) x (2*h*N). The game resamples any size
#              to the configured Scale, so you may also supply sharper art.
# Needs Pillow (pip install pillow).
import os, sys, re, argparse
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from common import *
from PIL import Image

ap = argparse.ArgumentParser()
ap.add_argument('--scale', type=int, default=2)
ap.add_argument('--out', default=os.path.join(ROOT, 'assets'))
args = ap.parse_args()
S = args.scale

vga = arrays(read('vgagrafx.c'))
alpha = arrays(read('alpha.c'))
pal = palette0()
tab = sprite_table(read('vgagrafx.c'))
infos = sprite_infos(tab)

def rgba(c, a=255):
    return ((c >> 16) & 255, (c >> 8) & 255, c & 255, a)

def scale_nearest(pixels, w, h):
    """pixels: row-major list of RGBA tuples -> bytes scaled by S (nearest)"""
    rows = []
    for y in range(h):
        row = b''.join(bytes(p) * S for p in pixels[y * w:(y + 1) * w])
        rows.extend([row] * S)
    return b''.join(rows)

def render_sprite(info):
    w, h = info['w'], info['h']
    img, mask = vga[info['img']], vga[info['mask']]
    rows_phys = h * 2
    # arrays shorter than w*h*2 (sprite 80) are laid out with their own stride; pad with transparent
    have_rows = min(rows_phys, len(mask) // w)
    stride = have_rows * w                       # bytes per plane in the actual array
    px = []
    for row in range(rows_phys):
        for col in range(w):
            for i in range(8):
                if row >= have_rows:
                    px.append((0, 0, 0, 0)); continue
                m = mask[row * w + col]
                if m & (0x80 >> i):
                    px.append((0, 0, 0, 0)); continue
                color = 0
                for plane in range(4):
                    b = img[plane * stride + row * w + col] if info['img'] != 'vgazero480' else 0
                    color |= (((b << i) & 0x80) >> (4 + plane))
                px.append(rgba(pal[color]))
    return 8 * w, rows_phys, px

n = 0
for info in infos:
    if info['alias'] >= 0:
        continue
    pw, ph, px = render_sprite(info)
    full = os.path.join(args.out, info['path'])
    os.makedirs(os.path.dirname(full), exist_ok=True)
    Image.frombytes('RGBA', (pw * S, ph * S), scale_nearest(px, pw, ph)).save(full, optimize=True)
    n += 1

# ---- font: 24x24 4bpp glyphs, four colour classes (gwrite's 'c' argument) ----
src = read('alpha.c')
m = re.search(r'ascii2vga\[0x5f\]\s*=\s*\{(.*?)\};', src, re.S)
entries = re.findall(r'\b(vga\w+|0)\b', re.sub(r'/\*.*?\*/', '', m.group(1), flags=re.S))
first_char = {}
for idx, e in enumerate(entries):
    if e != '0' and e not in first_char:
        first_char[e] = chr(32 + idx)
g = 0
for arr, ch in first_char.items():
    assert ch.upper() in GLYPH_CHARS or ch in GLYPH_CHARS, (arr, ch)
    ch = ch.upper() if ch.isalpha() else ch
    data = alpha[arr]
    for cls in range(4):
        px = []
        for y in range(24):
            for x in range(24):
                b = data[y * 12 + (x >> 1)]
                color = (b & 15) if (x & 1) else (b >> 4)
                color = remap(color, cls)
                px.append((0, 0, 0, 0) if color == 0 else rgba(pal[color]))
        full = os.path.join(args.out, glyph_path(cls, ch))
        os.makedirs(os.path.dirname(full), exist_ok=True)
        Image.frombytes('RGBA', (24 * S, 24 * S), scale_nearest(px, 24, 24)).save(full, optimize=True)
        g += 1
assert len(first_char) == len(GLYPH_CHARS), (len(first_char), len(GLYPH_CHARS))

# ---- title screen (640x400, palette 0) ----
t = read('xenon_title.c')
body = t[t.index('vga_title_data'):]
body = body[body.index('{') + 1: body.index('}')]
nib = [int(x) for x in body.split(',')]
assert len(nib) == 640 * 400 // 2
px = []
for b in nib:
    px.append(rgba(pal[b >> 4])); px.append(rgba(pal[b & 15]))
os.makedirs(os.path.join(args.out, 'title'), exist_ok=True)
Image.frombytes('RGBA', (640 * S, 400 * S), scale_nearest(px, 640, 400)).save(
    os.path.join(args.out, 'title', 'title.png'), optimize=True)

print('exported %d sprites, %d glyph images, 1 title at %dx scale -> %s' % (n, g, S, args.out))
