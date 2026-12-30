# Digger Remastered - Xbox 360 port. GPL-2.0-or-later (see COPYING).
# Shared parsing of the original built-in graphics for the asset tools.
import re, os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def read(name):
    return open(os.path.join(ROOT, name), encoding='latin1').read().replace('\r', '')

def arrays(src):
    """name -> list of byte values for every `Type name[]={0x..,...};`"""
    out = {}
    for m in re.finditer(r'\b(?:HUint3|Uint3)\s+(?:near\s+)?(\w+)\[\]\s*=\s*\{(.*?)\};', src, re.S):
        out[m.group(1)] = [int(x, 16) for x in re.findall(r'0x([0-9a-fA-F]{2})', m.group(2))]
    return out

def sprite_table(src):
    t = src[src.index('HUint3 *vgatable[]'):]
    t = t[t.index('{'):]
    t = re.sub(r'/\*.*?\*/', '', t, flags=re.S)
    names = re.findall(r'\bvga\w+', t)
    return [(names[2 * i], names[2 * i + 1]) for i in range(len(names) // 2)]

# ---- sprite geometry: (w bytes, h rows) as the game draws them (see drawing.c) ----
def dims(i):
    if i <= 81: return (4, 15)           # digger, bigger, graves, bags, gold, nobbin, hobbin, bonus
    if i <= 93 or i >= 114: return (2, 8)  # fireballs and explosions
    if i <= 101: return (5, 4)           # dirt tiles
    return {102: (2, 18), 103: (6, 6), 104: (2, 18), 105: (6, 6), 106: (6, 6), 107: (6, 8),
            108: (4, 10), 109: (4, 10), 110: (4, 12), 111: (4, 12), 112: (4, 12), 113: (4, 12)}[i]

def folder(i):
    if i == 0 or i == 31: return 'misc'
    if i <= 25: return 'digger1'
    if i <= 30 or 57 <= i <= 61: return 'graves'
    if i <= 56: return 'digger2'
    if i <= 68: return 'bags'
    if i <= 72: return 'nobbin'
    if i <= 80: return 'hobbin'
    if i == 81: return 'bonus'
    if i <= 87: return 'fireball_a'
    if i <= 93: return 'fireball_a'
    if i <= 101: return 'tiles'
    if i <= 107: return 'tunnel'
    if i <= 113: return 'hud'
    return 'fireball_b'

def sprite_infos(tab):
    infos = []
    for i, (im, mk) in enumerate(tab):
        alias = -1
        for j in range(i):
            if tab[j] == (im, mk):
                alias = j; break
        if im == 'vgazero480':
            base = mk[3:]
            base = base[:-4] if base.endswith('mask') else base
        else:
            base = im[3:]
        w, h = dims(i)
        infos.append(dict(idx=i, img=im, mask=mk, alias=alias, w=w, h=h,
                          path='sprites/%s/%03d_%s.png' % (folder(i), i, base)))
    return infos

GLYPH_CHARS = " .0123456789:_ABCDEFGHIJKLMNOPQRSTUVWXYZ"
GLYPH_NAMES = {' ': 'space', '.': 'dot', ':': 'colon', '_': 'underscore'}
CLASS_DIRS = ['default', 'green', 'red', 'yellow']      # gwrite colour class 0..3

def glyph_path(cls, ch):
    return 'font/%s/%s.png' % (CLASS_DIRS[cls], GLYPH_NAMES.get(ch, ch))

def palette0():
    s = read('xenon_pal.h')
    first = s.split('static const unsigned int')[1].split('};')[0]
    row = re.findall(r'\{([^{}]*)\}', first)[0]
    cols = [int(c.strip(), 16) for c in row.split(',')]
    return cols          # 0xFFRRGGBB x16, palette 0, normal intensity

def remap(color, c):
    """gwrite colour-class remap, exactly as vgawrite does"""
    if color == 10:
        if c == 2: return 12
        if c == 3: return 14
    elif color == 12:
        if c == 1: return 2
        if c == 2: return 4
        if c == 3: return 6
    return color
