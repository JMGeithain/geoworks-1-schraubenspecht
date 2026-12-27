"""Zeichenhilfe fuer make_sprites.py und make_icon.py: glatte Formen mit
cairo, Lauflaengen fuer DrawRuns (srmal.c), Maserung und Gras, Wiesenblumen.
Uebernommen aus Dame fuer FreeGEOS.
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
import math
import numpy as np
import cairocffi as cairo

EGA = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
       (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
OUT = (.17, .08, .05)                     # Umriss, dunkles Braun

# ------------------------------------------------------------- Zeichenhilfe
class C:
    """Flaeche w x h Einheiten; (ax, ay) = Bezugspunkt fuer das Programm"""
    def __init__(s, w, h, ax, ay, z):
        s.z = z/8; s.w, s.h = math.ceil(w*s.z), math.ceil(h*s.z)
        s.ax, s.ay = round(ax*s.z), round(ay*s.z)
        s.sf = cairo.ImageSurface(cairo.FORMAT_ARGB32, s.w*4, s.h*4)
        s.c = cairo.Context(s.sf); s.c.scale(4*s.z, 4*s.z)
        s.c.set_line_join(cairo.LINE_JOIN_ROUND); s.c.set_line_cap(cairo.LINE_CAP_ROUND)
        s.soft = .25                      # Anteil Rasterung
    def paint(s, fill, line=OUT, w=1.5):
        """den Pfad fuellen und umranden"""
        if line is not None:
            s.c.set_source_rgb(*line); s.c.set_line_width(2*w if fill is not None else w)
            s.c.stroke_preserve()
        if fill is not None: s.c.set_source_rgb(*fill); s.c.fill()
        else: s.c.new_path()
    def ell(s, x, y, rx, ry, fill, line=OUT, w=1.5, rot=0):
        s.c.new_path(); s.c.save(); s.c.translate(x, y); s.c.rotate(math.radians(rot)); s.c.scale(rx, ry); s.c.arc(0, 0, 1, 0, 7); s.c.restore(); s.paint(fill, line, w)
    def blob(s, pts, fill, line=OUT, w=1.5, closed=True):
        """glatte Kurve durch die Punkte (Catmull-Rom)"""
        n = len(pts); g = (lambda i: pts[i % n]) if closed else (lambda i: pts[max(0, min(n-1, i))])
        s.c.new_path(); s.c.move_to(*pts[0])
        for i in range(n if closed else n-1):
            a, b, c, d = g(i-1), g(i), g(i+1), g(i+2)
            s.c.curve_to(b[0]+(c[0]-a[0])/6, b[1]+(c[1]-a[1])/6, c[0]-(d[0]-b[0])/6, c[1]-(d[1]-b[1])/6, *c)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def poly(s, pts, fill, line=OUT, w=1.5, closed=True):
        s.c.new_path()
        for p in pts: s.c.line_to(*p)
        if closed: s.c.close_path()
        s.paint(fill, line, w)
    def rgba(s):
        """auf Bildpunkte gemittelt: Farbe 0..255 und Deckung 0..1"""
        a = np.frombuffer(bytes(s.sf.get_data()), np.uint8).reshape(s.h*4, s.w*4, 4).astype(float)
        a = a.reshape(s.h, 4, s.w, 4, 4).mean((1, 3)); al = a[..., 3]/255
        return a[..., 2::-1]/np.maximum(al, 1e-6)[..., None], al

def hexc(v): return tuple(int(v[i:i+2], 16)/255 for i in (0, 2, 4))


GOLD, GOLDL, GOLDD = hexc('ffcc33'), hexc('ffff99'), hexc('cc9933')
def stern(z, r):
    g = C(16, 16, 8, 8, z); p = []
    for i in range(8): a = math.pi*i/4; q = r if not i & 1 else r*.3; p.append((8+q*math.sin(a), 8-q*math.cos(a)))
    g.poly(p, hexc('ffff99') if r < 7 else (1,1,1), GOLD, .7); return g
def falter(z, o):
    """Schmetterling, o = wie weit die Fluegel offen sind"""
    g = C(28, 24, 14, 12, z)
    for sx in (-1, 1):
        g.ell(14+sx*6.5*o, 8, 6*o, 6.4, hexc('6699ff'), hexc('333366'), .9, sx*-20); g.ell(14+sx*5*o, 16, 4.6*o, 4.8, hexc('99ccff'), hexc('333366'), .9)
        g.ell(14+sx*7*o, 7.5, 2*o, 2.4, (1,1,1), None)
        g.blob([(14,6),(14+sx*2,3),(14+sx*4,1.6)], None, hexc('333366'), .9, False)
    g.ell(14, 12, 1.5, 6.5, hexc('333366'), None); return g
def bluete(z, k):
    """Wiesenblumen, Bezugspunkt unten"""
    if k == 3:                                      # Pilz
        g = C(30, 30, 15, 28, z)
        g.blob([(11,16),(19,16),(20,26),(15,28),(10,26)], hexc('ffffcc'), OUT, 1.1)
        g.blob([(2,16),(5,7),(15,2),(25,7),(28,16),(15,19)], hexc('cc3333'), OUT, 1.2)
        for x, y, r in ((9,10,2),(16,6.5,2.3),(22,12,1.9),(14,14,1.6)): g.ell(x, y, r, r*.85, (1,1,1), None)
        return g
    if k == 4:                                      # Klee
        g = C(20, 20, 10, 18, z)
        for a in (0, 1, 2):
            w = math.radians(-90+120*a); g.ell(10+4.4*math.cos(w), 10+4*math.sin(w), 4.2, 3.8, hexc('339933'), hexc('006633'), .8)
            g.ell(10+4*math.cos(w), 10+3.6*math.sin(w), 1.8, 1.6, hexc('66cc66'), None)
        return g
    g = C(18, 22, 9, 20, z)
    g.blob([(9,8),(8.4,14),(9.4,20)], None, hexc('006633'), 1.5, False); g.ell(12, 16, 3.2, 1.5, hexc('339933'), hexc('006633'), .5, -25)
    col = ('ffffff', 'ffcc33', 'cc99ff')[k]
    for a in range(7): w = math.tau*a/7; g.ell(9+4.2*math.cos(w), 7.6+3.7*math.sin(w), 2.5, 2.3, hexc(col), hexc('336633'), .5)
    g.ell(9, 7.6, 2.2, 1.9, hexc('ffcc00' if k != 1 else '996600'), None); return g

# ------------------------------------------------------------ Lauflaengen
def row_code(r):
    """eine Zeile: 1..63 = so viele Punkte frei, 64..127 = n-63 mal die
    folgende Farbe, 128..255 = n-127 einzelne Farben folgen, 0 = Ende"""
    r = [int(v) for v in r]; out, i, n = [], 0, len(r)
    while n and r[n-1] < 0: n -= 1
    def run(i):
        j = i
        while j < n and r[j] == r[i]: j += 1
        return j-i
    while i < n:
        k = run(i)
        if r[i] < 0: k = min(k, 63); out.append(k); i += k; continue
        if k >= 3: k = min(k, 64); out += [63+k, r[i]]; i += k; continue
        j = i
        while j < n and j-i < 128 and r[j] >= 0 and run(j) < 3: j += 1
        out += [127+j-i]+r[i:j]; i = j
    return out+[0]
def packed(pix):
    """-> Tabelle der Zeilenanfaenge (je 2 Byte, ab Chunkanfang), dann die
    Zeilen; gleiche Zeilen nur einmal"""
    h = pix.shape[0]; tab, dat, seen = [], [], {}
    for r in pix:
        c = tuple(row_code(r))
        if c not in seen: seen[c] = 2*h+len(dat); dat += c
        o = seen[c]; tab += [o & 255, o >> 8]
    return tab+dat

# -------------------------------------------------- Maserung und Gras, 128 x 64
def grain():
    """Holz: Stufen 0..15, setzt sich an allen Raendern nahtlos fort"""
    rng = np.random.default_rng(7); f = np.zeros((64, 128)); y, x = np.mgrid[0:64, 0:128]
    warp = 2.2*np.sin(math.tau*(x/128+.1))+1.3*np.sin(math.tau*(2*x/128+.6))+.9*np.sin(math.tau*(x/128+2*y/64))
    for k, a in ((3, 1.), (7, .8), (13, .6), (21, .45)): f += a*np.sin(math.tau*(k*(y+warp)/64)+rng.uniform(0, 6)+.8*np.sin(math.tau*x/128+k))
    for _ in range(230):                          # Poren
        px, py, l = rng.integers(128), rng.integers(64), rng.integers(4, 15)
        f[py, (px+np.arange(l)) % 128] -= rng.uniform(.4, 1.6)
    f = (f-f.mean())/f.std(); return np.clip(np.round(8.5+3.1*f), 0, 15).astype(int)
def grass():
    rng = np.random.default_rng(3); y, x = np.mgrid[0:64, 0:128]
    f = 6.2+1.1*np.sin(math.tau*(x/128+2*y/64))+1.0*np.sin(math.tau*(3*x/128-y/64+.3))+rng.normal(0, .45, (64, 128))
    for _ in range(330):                          # Halme: unten dunkel, oben hell
        px, py, l, s = rng.integers(128), rng.integers(64), rng.integers(4, 9), rng.uniform(-.45, .45); hi = rng.uniform(2, 6.5)
        for i in range(l): f[(py-i) % 64, int(px+s*i) % 128] = 4+hi*(i+1)/l+1.2; f[(py-i) % 64, int(px+s*i+1) % 128] -= .8
    return np.clip(np.round(f), 0, 15).astype(int)
