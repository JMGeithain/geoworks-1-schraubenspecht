#!/usr/bin/env python3
"""Programmsymbol von Schraubenspecht: der Specht zieht eine Schraube aus dem
Brett. Zeichnet icon/icon_specht.pcx (64 x 40) und icon_specht48.pcx (48 x 30),
8-Bit-PCX; Index 0 = durchsichtig, 1..16 = GEOS-Farbe + 1. Wer das Symbol im
Icon-Editor nachbearbeitet, ruft danach nur noch build.sh auf.
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
from pathlib import Path
import struct
import numpy as np
from zeichnen import C, EGA

E = [tuple(v/255 for v in c) for c in EGA]
BLACK, RED, LRED, BROWN, LGREY, DGREY, YEL, WHITE, GREEN, LGREEN = (E[i] for i in (0, 4, 12, 6, 7, 8, 14, 15, 2, 10))

def head(g, x, y, s):
    """Kopf von der Seite, Schnabel nach links"""
    p = lambda *q: [(x+a*s, y+b*s) for a, b in q]
    g.poly(p((-.75,-.25),(-2.3,.12),(-.75,.42)), LGREY, BLACK, 1)
    g.ell(x, y, s, s*.97, BLACK, BLACK, .5)
    g.blob(p((-.8,.1),(-.3,-.45),(.45,-.25),(.65,.4),(0,.72)), WHITE, None)
    g.blob(p((-.7,-.65),(-.15,-1.15),(.7,-1.15),(1.3,-.8),(.95,-.4),(.2,-.6)), LRED, BLACK, .9)
    g.ell(x-.2*s, y+.02*s, .26*s, .3*s, BLACK, None)
def screw(g, x, y, r):
    g.ell(x, y, r, r, LGREY, BLACK, 1); g.ell(x-.4, y-.4, r*.7, r*.7, WHITE, None)
    g.poly([(x-r*.5,y),(x+r*.5,y)], None, BLACK, 1.3, False); g.poly([(x,y-r*.5),(x,y+r*.5)], None, BLACK, 1.3, False)
def icon(w, h):
    g = C(64, 40, 0, 0, h/5)
    g.poly([(2,2),(31,2),(31,38),(2,38)], YEL, BLACK, 1.1)               # Brett
    g.poly([(2,35),(31,35),(31,38),(2,38)], BROWN, None)
    g.poly([(6,6),(13,6),(13,33),(6,33)], LGREEN, BLACK, 1)              # Holz
    screw(g, 9.5, 10.5, 4); screw(g, 9.5, 28.5, 4)
    g.ell(22, 28, 3, 3, BLACK, None)
    g.blob([(46,20),(57,23),(61,33),(58,42),(42,42),(40,30)], WHITE, BLACK, 1.1)
    g.blob([(53,21),(61,26),(63,36),(60,43),(53,42),(51,30)], BLACK, None)
    for y in (29, 34): g.poly([(54,y),(60,y-1)], None, WHITE, 1.6, False)
    head(g, 47, 15.5, 10); screw(g, 22, 16.5, 4.6)
    rgb, al = g.rgba(); d = ((rgb[..., None, :]-np.array(EGA, float)[None, None])**2).sum(3)
    return np.where(al >= .5, d.argmin(2), -1)

def rle(row):
    out, i = bytearray(), 0
    while i < len(row):
        n = 1
        while i+n < len(row) and row[i+n] == row[i] and n < 63: n += 1
        out += bytes((0xC0|n, row[i])) if n > 1 or row[i] >= 0xC0 else bytes((row[i],)); i += n
    return out

r = Path(__file__).resolve().parent.parent
pal = bytearray(768)
for i, rgb in enumerate(EGA): pal[3*i+3:3*i+6] = bytes(rgb)
for W, H, name in ((64, 40, 'icon_specht'), (48, 30, 'icon_specht48')):
    img = (icon(W, H)+1).tolist(); assert (len(img[0]), len(img)) == (W, H)
    hdr = struct.pack('<BBBBHHHHHH', 10, 5, 1, 8, 0, 0, W-1, H-1, 72, 72)+b'\0'*48+bytes((0, 1))+struct.pack('<HH', W, 1)+b'\0'*58
    (r/'icon'/(name+'.pcx')).write_bytes(hdr+b''.join(rle(x) for x in img)+b'\x0c'+pal)
