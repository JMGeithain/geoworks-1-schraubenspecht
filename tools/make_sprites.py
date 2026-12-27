#!/usr/bin/env python3
"""Zeichnet die Bilder von Schraubenspecht (Specht, Holzwurm, Schrauben, Wald)
und schreibt app/bilder.h (Palette, Nummern, Masse) sowie app/daten.bin.

daten.bin: Anzahl der Teile (Wort), ihre Groessen (je ein Wort), dann die
Teile. tools/pack_geo.py macht aus jedem eine Ressource von SPECHT.GEO:
    0       TexWood und TexGrass: je 128 x 64 Helligkeiten 0..15
    1       die Bretter aus tools/bretter.txt; vorn steht je Brett sein Anfang
    2 ...   Bilder in fuenf Groessen, siehe sprRes und sprOff in bilder.h

Alle Bilder benutzen eine eigene Palette aus 16 Reihen zu 16 Helligkeiten:
Farbe = 16 * Reihe + Helligkeit. Schatten und Licht sind damit einfach ein paar
Stufen weniger oder mehr. Fuer 16 Farben steht eine Umrechnungstabelle dabei.

Aufruf: python3 tools/make_sprites.py    (braucht numpy, pillow, cairocffi)
Copyright 2026 Johannes Moeller, Syhra - Apache License 2.0"""
import struct
from pathlib import Path
from zeichnen import *

SCALES = (6, 8, 11, 14, 18)               # 0,75fach bis 2,25fach
BLOCK = 20000                             # hoechste Groesse eines Bilderblocks

# ------------------------------------------------------------- Die Palette
# je Reihe: dunkel, mittel, hell
RAMPS = [('000000','7f7f7f','ffffff'),    # 0 grau
         ('6e4522','d9a866','ffe9bd'),    # 1 Ahorn: das Brett
         ('3c0a10','c8323a','ffa8a0'),    # 2 rot      \
         ('4a1c06','e07a24','ffd29a'),    # 3 orange    |
         ('4e3606','e6b428','fff2a0'),    # 4 gelb      | die Hoelzer
         ('0c3214','4c9e34','c4ec8c'),    # 5 gruen     |
         ('0c1e4c','3c78c8','b4dcff'),    # 6 blau      |
         ('2c1048','9454b8','e8c4fa'),    # 7 violett   |
         ('24100a','8c5230','dca878'),    # 8 Nussbaum /
         ('180e0a','64463a','b49a86'),    # 9 Rinde
         ('1c222c','8c98a8','ffffff'),    # 10 Stahl
         ('10401a','58a83c','c8ec78'),    # 11 Gras
         ('4c94d0','a4d4f4','f4fcff'),    # 12 Himmel
         ('08281e','2c6e4a','8cc48c'),    # 13 Tannen
         ('7a3440','f0988c','ffe4d4'),    # 14 Wurm
         ('4c8a6c','8cc494','d4ecc0')]    # 15 ferne Huegel
def ramps():
    p = []
    for r in RAMPS:
        a, b, c = (np.array(hexc(h))*255 for h in r)
        for i in range(16): t = i/15; p.append(a+(b-a)*t*2 if t < .5 else b+(c-b)*(t*2-1))
    return np.round(np.array(p)).astype(int)
PAL = ramps(); INK = 9*16                      # Umriss: ganz dunkles Braun
def topal(rgb):
    v = rgb.reshape(-1, 3); wt = np.array([.8, 1.1, .7]); u, inv = np.unique(np.round(v).astype(int), axis=0, return_inverse=True)
    d = (((u[:, None]-PAL[None])*wt)**2).sum(2); return d.argmin(1)[inv.reshape(-1)].reshape(rgb.shape[:2])

# ----------------------------------------------------------- Der Buntspecht
BLK, BLK2, WHT, RED, REDL = hexc('2a2a34'), hexc('4c4c5c'), hexc('fff8ee'), hexc('d8323a'), hexc('f47a70')
CRM, BEAK, BEAKD, FOOT = hexc('f6e2c2'), hexc('8c98a8'), hexc('566070'), hexc('9a7a5c')
def wing(g, pts, bars):
    g.blob(pts, BLK)
    for a, b in bars: g.poly([a, b], None, WHT, 2.6, False)

def specht(z, cheer=False):
    """sitzt auf dem Ast, Bezugspunkt: Krallen"""
    g = C(112, 112, 56, 104, z); cx = 56
    # Schwanz haengt hinter dem Ast
    g.poly([(cx-9,90),(cx+9,90),(cx+7,111),(cx,107.5),(cx-7,111)], BLK, OUT, 1.4)
    if cheer:
        for sx in (-1, 1): wing(g, [(cx+sx*18,64),(cx+sx*30,46),(cx+sx*42,26),(cx+sx*50,24),(cx+sx*52,36),(cx+sx*48,54),(cx+sx*36,72),(cx+sx*22,82)],
                               [((cx+sx*34,46),(cx+sx*46,52)), ((cx+sx*30,56),(cx+sx*42,63)), ((cx+sx*40,35),(cx+sx*50,40))])
    # Bauch
    g.blob([(cx,46),(cx+20,56),(cx+26,76),(cx+18,95),(cx,101),(cx-18,95),(cx-26,76),(cx-20,56)], CRM)
    g.blob([(cx,86),(cx+15,84),(cx+17,93),(cx,100),(cx-17,93),(cx-15,84)], REDL, None)
    if not cheer:
        for sx in (-1, 1): wing(g, [(cx+sx*17,55),(cx+sx*27,60),(cx+sx*32,76),(cx+sx*27,94),(cx+sx*20,98),(cx+sx*19,80)],
                               [((cx+sx*22,68),(cx+sx*30,66)), ((cx+sx*22,77),(cx+sx*31,75)), ((cx+sx*22,86),(cx+sx*29,84))])
    # Kopf
    g.blob([(cx,8),(cx+18,12),(cx+28,28),(cx+27,46),(cx+15,57),(cx,60),(cx-15,57),(cx-27,46),(cx-28,28),(cx-18,12)], BLK)
    for sx in (-1, 1): g.blob([(cx+sx*4,28),(cx+sx*14,20),(cx+sx*24,28),(cx+sx*24.5,44),(cx+sx*13,54),(cx+sx*3,50)], WHT, None)
    g.blob([(cx-3,44),(cx+3,44),(cx+9,56),(cx,58),(cx-9,56)], CRM, None)
    # rote Haube mit Schopf
    g.blob([(cx-20,17),(cx-12,6),(cx-9,-1.5+4),(cx-3,5),(cx+3,1),(cx+6,6),(cx+14,4),(cx+13,9),(cx+20,17),(cx+9,18),(cx,24),(cx-9,18)], RED)
    g.blob([(cx-14,14),(cx-6,9),(cx+5,9),(cx,13)], REDL, None)
    for sx in (-1, 1): g.ell(cx+sx*20, 44, 3.8, 2.8, hexc('ffb4a8'), None)
    # Fuesse
    for sx in (-1, 1):
        for k in (-4, 0, 4): g.ell(cx+sx*9+k, 101, 2.4, 4.4, FOOT, OUT, .8)
    return g
def eyes(z, kind):
    """Bezugspunkt: Mitte zwischen den Augen"""
    g = C(44, 22, 22, 11, z); d = 11; dark = hexc('1c1418')
    for sx in (-1, 1):
        x = 22+sx*d
        if kind in 'LMRDU':
            g.ell(x, 11, 6, 7.2, (1,1,1), dark, 1.1); px = x+{'L':-2.3,'R':2.3}.get(kind, 0); py = 11+{'D':2.6,'U':-2.4}.get(kind, .4)
            g.ell(px, py, 3.6, 4.4, dark, None); g.ell(px-1.2, py-1.7, 1.4, 1.4, (1,1,1), None)
        elif kind == 'B': g.blob([(x-5.5,11),(x-2.5,13.6),(x+2.5,13.6),(x+5.5,11)], None, dark, 2.1, False)
        elif kind == 'H': g.blob([(x-5.5,13.5),(x-2.8,8.6),(x+2.8,8.6),(x+5.5,13.5)], None, dark, 2.4, False)
        else:
            g.ell(x, 12.5, 5.2, 6, (1,1,1), dark, 1.1); g.ell(x, 14.2, 3.3, 3.8, dark, None); g.ell(x-1, 13, 1.3, 1.3, (1,1,1), None)
            g.blob([(x+sx*6,6.4),(x,4),(x-sx*5,2)], None, dark, 1.9, False)
    return g
def beak(z, kind):
    """Bezugspunkt: Schnabelwurzel"""
    g = C(24, 26, 12, 4, z)
    if kind == 'O':
        g.blob([(6,7),(12,9),(18,7),(15,17),(12,20),(9,17)], hexc('b04848'), OUT, 1.1); g.ell(12, 15, 2.6, 2.4, hexc('ff9c94'), None)
        g.poly([(4.6,5),(12,1.6),(19.4,5),(15,8.6),(12,12.4),(9,8.6)], BEAK, OUT, 1.2)
    else:
        g.poly([(5,5),(12,1.6),(19,5),(14.4,15),(12,23.6),(9.6,15)], BEAK, OUT, 1.2); g.poly([(12.4,4),(17,5.6),(13.8,14),(12.2,20)], BEAKD, None)
    g.poly([(9.2,4.8),(12,3.4),(12,12)], hexc('dfe6ee'), None)
    return g

def flug(z, up, right=False):
    """fliegt nach links (oder rechts); Bezugspunkt: Koerpermitte"""
    g = C(108, 84, 54, 46, z)
    if right: g.c.translate(108, 0); g.c.scale(-1, 1)
    g.poly([(78,44),(103,40),(98,48),(104,54),(78,56)], BLK, OUT, 1.4)
    if up: wing(g, [(48,40),(56,18),(74,4),(82,6),(80,22),(72,42)], [((60,24),(74,28)), ((65,14),(78,17)), ((56,33),(70,37))])
    g.blob([(28,40),(44,33),(66,36),(84,48),(68,60),(46,62),(30,55)], CRM)
    g.blob([(66,52),(82,48),(72,58),(58,61)], REDL, None)
    g.blob([(34,37),(50,32),(68,36),(85,47),(66,46),(46,43)], BLK, None)
    side_head(g, 28, 38)
    if up: wing(g, [(44,46),(50,22),(62,6),(72,4),(72,20),(66,46),(56,52)], [((52,28),(66,30)), ((57,16),(70,18)), ((48,38),(64,40))])
    else: wing(g, [(44,42),(66,42),(72,60),(70,78),(60,80),(50,64)], [((51,56),(68,54)), ((55,67),(70,66))])
    return g
def side_head(g, x, y):
    """Kopf von der Seite, Schnabel nach links"""
    g.poly([(x-10,y-4),(x-27,y+1),(x-10,y+5)], BEAK, OUT, 1.2); g.poly([(x-10,y+1),(x-25,y+1.2),(x-10,y+4)], BEAKD, None)
    g.ell(x, y, 13.5, 13, BLK)
    g.blob([(x-11,y+1),(x-4,y-6),(x+6,y-3),(x+9,y+6),(x-1,y+9)], WHT, None)
    g.blob([(x-9,y-9),(x-2,y-15),(x+9,y-15),(x+17,y-11),(x+13,y-5),(x+3,y-8)], RED)
    g.ell(x-2, y-1, 4, 4.6, (1,1,1), OUT, .9); g.ell(x-3.2, y-.8, 2.3, 2.9, hexc('1c1418'), None); g.ell(x-4, y-2, .9, .9, (1,1,1), None)
def klopf(z, hit):
    """haengt am Brett und haemmert; Bezugspunkt: Schnabelspitze (links)"""
    g = C(84, 92, 6, 34, z); dx = 0 if hit else 11
    g.poly([(48,66),(60,66),(72,90),(62,87),(56,91)], BLK, OUT, 1.4)
    g.blob([(38,36),(52,32),(64,44),(66,62),(56,76),(42,70),(36,52)], CRM)
    g.blob([(46,66),(58,68),(56,76),(44,72)], REDL, None)
    wing(g, [(48,36),(60,38),(70,54),(70,72),(62,78),(52,58)], [((54,50),(66,48)), ((58,60),(70,59))])
    side_head(g, 33+dx, 33-(0 if hit else 3))
    for k in (0, 6): g.ell(38+k, 70, 2.3, 4, FOOT, OUT, .8)
    return g

# --------------------------------------------------- Der Holzwurm im Loch
def wurm(z, k):
    """Bezugspunkt: Lochmitte. k: 0 nur Augen, 1 halb, 2 links, 3 rechts, 4 lacht"""
    g = C(34, 40, 17, 32, z); W, WD = hexc('f8b8a4'), hexc('e08c80'); dark = hexc('1c1418'); x = 17; y = (30, 24, 15, 15, 14)[k]
    g.c.save(); g.c.new_path(); g.c.rectangle(0, 0, 34, 32); g.c.arc(17, 32, 7.4, 0, math.pi); g.c.clip()
    if k:
        g.blob([(x-7,y),(x+7,y),(x+7.2,34),(x+6,42),(x-6,42),(x-7.2,34)], W)
        for r in range(int(y)+9, 40, 5): g.blob([(x-6.4,r),(x,r+2),(x+6.4,r)], None, WD, 1.3, False)
        g.ell(x, y, 9, 8.6, W); g.ell(x-5.4, y+3.4, 2, 1.4, hexc('f07c74'), None); g.ell(x+5.4, y+3.4, 2, 1.4, hexc('f07c74'), None)
        # Eichelhut
        g.blob([(x-9.4,y-4),(x-6,y-9.6),(x,y-11),(x+6,y-9.6),(x+9.4,y-4),(x,y-2.6)], hexc('8c5230'), OUT, 1.1); g.poly([(x,y-10.6),(x+1,y-14)], None, OUT, 1.8, False)
        for q in (-5, 0, 5): g.ell(x+q, y-6.4, 1.3, 1, hexc('b87848'), None)
    else: g.ell(x, 32, 7.6, 7.6, hexc('24140c'), None)
    if k == 4:
        for sx in (-1, 1): g.blob([(x+sx*3.6-2.4,y+1),(x+sx*3.6,y-1.6),(x+sx*3.6+2.4,y+1)], None, dark, 1.4, False)
        g.blob([(x-3,y+3),(x,y+4),(x+3,y+3),(x,y+6.6)], hexc('9c3838'), None)
    else:
        for sx in (-1, 1): g.ell(x+sx*3.6, y, 2.7, 3.2, (1,1,1), dark, .7); g.ell(x+sx*3.6+(0, 0, -1, 1)[k], y+.2, 1.5, 1.9, dark, None)
        if k > 1: g.blob([(x-2.2,y+4.4),(x,y+5.6),(x+2.2,y+4.4)], None, dark, 1.1, False)
    g.c.restore(); return g

# ------------------------------------------------- Schrauben und Loecher
S1, S2, S3, SD = hexc('8c98a8'), hexc('c9d2dc'), hexc('ffffff'), hexc('3c4654')
def kreuz(g, x, y, r, a, col, w):
    for k in (0, 1): t = math.radians(a+90*k); g.poly([(x-r*math.cos(t), y-r*math.sin(t)), (x+r*math.cos(t), y+r*math.sin(t))], None, col, w, False)
def kopf(g, x, y, r, a):
    g.ell(x, y, r, r, S1, hexc('1c222c'), 1.3); g.ell(x-.8, y-.8, r-1.6, r-1.6, S2, None); g.ell(x+.3, y+.4, r-2.6, r-2.6, hexc('aeb8c4'), None)
    g.c.new_path(); g.c.arc(x, y, r-1.7, math.pi*1.02, math.pi*1.62); g.paint(None, S3, 1.5)
    kreuz(g, x+.5, y+.6, r*.56, a, S3, 3.3); kreuz(g, x, y, r*.56, a, SD, 3)
def schraube(z, a):
    """eingedreht; Bezugspunkt: Lochmitte"""
    g = C(26, 26, 13, 13, z); kopf(g, 13, 13, 10.4, a); return g
def heraus(z, a):
    """herausgedreht, schwebt schraeg; Bezugspunkt: Spitze"""
    g = C(44, 52, 13, 47, z)
    g.poly([(24.6,17),(32,20.6),(18,42),(13,47),(12.4,38.6)], S1, hexc('1c222c'), 1.2)
    g.poly([(25.4,18.4),(27.6,19.4),(14.6,41),(13.6,40)], S3, None)
    for k in range(5): x = 25.6-k*3; y = 23.4+k*4.4; g.poly([(x-3.2,y-2.4),(x+3.8,y+2.2)], None, SD, 1.2, False)
    kopf(g, 29, 14, 12.2, a); return g
def loch(z, kind):
    g = C(26, 26, 13, 13, z)
    if kind == 0:                                   # Loch im Brett
        g.ell(13, 13, 8.8, 8.8, hexc('b07c44'), None); g.ell(13.6, 13.8, 8.2, 8.2, hexc('ffe9bd'), None)
        g.ell(13, 13, 7.6, 7.6, hexc('24140c'), None); g.ell(13.6, 14.6, 5.8, 5.4, hexc('46301c'), None)
    else:                                           # Bleistiftkreuz: hier kann gebohrt werden
        for i in range(8): t = math.tau*i/8; g.poly([(13+9*math.cos(t), 13+9*math.sin(t)), (13+9*math.cos(t+.45), 13+9*math.sin(t+.45))], None, hexc('8c6238'), 1.5, False)
        kreuz(g, 13, 13, 4, 45, hexc('8c6238'), 1.6)
    return g
def goldstern(z, on):
    g = C(34, 34, 17, 18, z); p = []
    for i in range(10): a = math.pi*i/5; r = 15 if not i & 1 else 6.6; p.append((17+r*math.sin(a), 18-r*math.cos(a)))
    g.poly(p, hexc('e6b428') if on else hexc('b4b4b4'), OUT if on else hexc('7f7f7f'), 1.4)
    if on: g.poly([(17,18-12),(17-3.4,18-4.4),(17-11,18-3.6),(17-6,18+1),(17-5,18-2),(17-1,18-4)], hexc('fff2a0'), None)
    return g
def puff(z, r):
    g = C(26, 22, 13, 14, z)
    for x, y, q in ((-6,2,.62),(5,3,.6),(0,-2,.8)): g.ell(13+x*r, 13+y*r, 9*q*r, 8*q*r, hexc('f6e2c2'), hexc('d0b48c'), .7)
    for x, y, q in ((-6,2,.62),(5,3,.6),(0,-2,.8)): g.ell(13+x*r-.6, 13+y*r-.6, 9*q*r-1.2, 8*q*r-1.2, hexc('fff4dc'), None)
    return g

# ------------------------------------------------------------------ Der Wald
def tanne(z, k):
    h, w = ((104, 60), (76, 46))[k]; g = C(w, h, w/2, h-2, z); x = w/2; dk, md, lt = hexc('14442e'), hexc('2c6e4a'), hexc('4c9268')
    g.poly([(x-4,h-30),(x+4,h-30),(x+4,h-2),(x-4,h-2)], hexc('64463a'), OUT, 1.1)
    for i in range(4):
        t = 3-i; y0 = 3+(h-26)*t*.21; y1 = y0+(h-22)*.36; r = (w/2-2)*(.42+.19*t); n = 5; p = [(x, y0)]
        for q in range(n+1): u = -1+2*q/n; p.append((x-u*r, y1+(3.4 if q & 1 else 0)-abs(u)*2))
        g.poly(p, md, hexc('0c3424'), 1.2); g.poly([(x-1,y0+4),(x-r*.72,y1-2),(x-r*.36,y1-1),(x-r*.1,y0+(y1-y0)*.5)], lt, None); g.poly([(x+2,y0+7),(x+r*.8,y1-1),(x+r*.4,y1)], dk, None)
    return g
def wolke(z, k):
    w, h = ((104, 42), (70, 30))[k]; g = C(w, h, 0, 0, z); q = w/104
    L = [(24,28,18,12),(46,20,20,17),(70,22,19,15),(86,30,15,10),(52,31,34,9)]
    for x, y, a, b in L: g.ell(x*q, y*q, a*q, b*q, hexc('dff0fb'), None)
    for x, y, a, b in L[:4]: g.ell(x*q-1, y*q-2, (a-2)*q, (b-3)*q, (1,1,1), None)
    return g
def sonne(z):
    g = C(64, 64, 32, 32, z)
    for i in range(12): t = math.tau*i/12; g.poly([(32+20*math.cos(t-.12),32+20*math.sin(t-.12)),(32+30*math.cos(t),32+30*math.sin(t)),(32+20*math.cos(t+.12),32+20*math.sin(t+.12))], hexc('fff2a0'), None)
    g.ell(32, 32, 18.5, 18.5, hexc('f4d050'), None); g.ell(30.6, 30.6, 15.5, 15.5, hexc('fff2a0'), None)
    for sx in (-1, 1): g.blob([(32+sx*7-2.6,31),(32+sx*7,28.4),(32+sx*7+2.6,31)], None, hexc('a87414'), 1.6, False)
    g.blob([(25,36),(32,40.6),(39,36)], None, hexc('a87414'), 1.6, False); return g

def sprites(z):
    S = {}
    for i in range(6): S['SCREW%d'%i] = schraube(z, i*15+20)
    for i in range(6): S['OUT%d'%i] = heraus(z, i*15+20)
    S['HOLE'] = loch(z, 0); S['MARK'] = loch(z, 1)
    S['SIT'] = specht(z); S['CHEER'] = specht(z, True)
    for k in 'LMRDUBHS': S['EYE_'+k] = eyes(z, k)
    S['BEAK_N'] = beak(z, 'N'); S['BEAK_O'] = beak(z, 'O')
    S['FLYL0'] = flug(z, True); S['FLYL1'] = flug(z, False); S['FLYR0'] = flug(z, True, True); S['FLYR1'] = flug(z, False, True)
    S['PECK0'] = klopf(z, False); S['PECK1'] = klopf(z, True)
    for k in range(5): S['WORM%d'%k] = wurm(z, k)
    S['GOLD'] = goldstern(z, True); S['GREY'] = goldstern(z, False)
    for i, r in enumerate((3, 5, 7.4)): S['STAR%d'%i] = stern(z, r)
    for i, r in enumerate((.5, .8, 1.1)): S['PUFF%d'%i] = puff(z, r)
    for i, o in enumerate((1, .62, .25)): S['BFLY%d'%i] = falter(z, o)
    for k in range(5): S['DECO%d'%k] = bluete(z, k)
    for k in range(2): S['FIR%d'%k] = tanne(z, k)
    for k in range(2): S['CLOUD%d'%k] = wolke(z, k)
    S['SUN'] = sonne(z)
    return S

# ------------------------------------------------- Umrechnung fuer 16 Farben
# 16 Farben von Hand gemischt; je Reihe: (bis zu dieser Helligkeit, Farbe, Farbe)
EGAMIX = [[(1,0,0),(4,0,8),(6,8,8),(8,8,7),(10,7,7),(13,7,15),(15,15,15)],      # grau
          [(2,0,6),(5,6,6),(8,6,14),(9,14,7),(14,14,15),(15,15,15)],            # Ahorn
          [(1,0,0),(4,0,4),(7,4,4),(9,4,12),(12,12,12),(15,12,15)],             # rot
          [(2,0,6),(5,6,6),(8,6,12),(12,12,14),(15,14,15)],                     # orange
          [(2,0,6),(4,6,6),(11,6,14),(15,14,14)],                                # gelb
          [(1,0,0),(4,0,2),(7,2,2),(9,2,10),(12,10,10),(15,10,15)],             # gruen
          [(1,0,0),(4,0,1),(6,1,1),(8,1,9),(12,9,9),(15,11,15)],                # blau
          [(1,0,0),(4,0,5),(7,5,5),(9,5,13),(12,13,13),(15,13,15)],             # violett
          [(1,0,0),(5,0,6),(9,6,6),(12,6,7),(15,6,14)],                         # Nussbaum
          [(2,0,0),(5,0,6),(8,0,6),(10,8,6),(15,6,7)],                          # Rinde
          [(1,0,0),(4,0,8),(5,8,8),(7,8,7),(9,7,7),(12,7,15),(15,15,15)],       # Stahl
          [(3,0,2),(9,2,2),(11,2,10),(15,10,10)],                               # Gras
          [(5,9,11),(12,11,15),(15,15,15)],                                     # Himmel
          [(2,0,0),(6,0,2),(9,2,2),(15,2,10)],                                  # Tannen
          [(3,4,8),(8,12,12),(12,12,15),(15,15,15)],                            # Wurm
          [(6,2,7),(9,2,7),(11,10,7),(15,10,15)]]                               # ferne Huegel
def tables():
    """je Farbe zwei Nummern, die sich schachbrettartig abwechseln"""
    b = [EGAMIX[r][next(k for k in range(len(EGAMIX[r])) if i <= EGAMIX[r][k][0])][1:] for r in range(16) for i in range(16)]
    return [p[0] for p in b], [p[1] for p in b]

HEAD = """/***********************************************************************
 *
 *  PROJEKT:   Schraubenspecht 1.0 fuer GeoWorks 1.*
 *  DATEI:     bilder.h  -  Palette, Nummern und Masse der Bilder
 *
 *  ERZEUGT von tools/make_sprites.py - nicht von Hand aendern.
 *  Die Bilder selbst stehen in daten.bin.
 *
 ***********************************************************************/

"""
def bretter(path):
    lev = [[int(v) for l in b.splitlines() if not l.startswith('#') for v in l.split(',') if v.strip()] for b in path.read_text().split('\n\n')]
    lev = [bytes(l) for l in lev if l]; off, p = [], 2*len(lev)
    for l in lev: off.append(p); p += len(l)
    return len(lev), struct.pack('<%dH'%len(lev), *off)+b''.join(lev)
def main():
    root = Path(__file__).resolve().parent.parent; T = tables()
    sets = [sprites(z) for z in SCALES]; names = list(sets[0]); arr = lambda d, n=20: ',\n'.join('    '+','.join(str(int(v)) for v in d[i:i+n]) for i in range(0, len(d), n))
    nlev, lev = bretter(root/'tools/bretter.txt')
    blocks = [bytes(int(v) for f in (grain, grass) for v in f().reshape(-1)), lev]
    res, off, prev = [], [], {}
    for i, S in enumerate(sets):
        cur = bytearray(); rr, oo = [], []
        for n in names:
            rgb, al = S[n].rgba(); pix = np.where(al >= .5, topal(rgb), -1); prev[i, n] = pix; d = bytes(packed(pix))
            if cur and len(cur)+len(d) > BLOCK: blocks.append(bytes(cur)); cur = bytearray()
            rr.append(len(blocks)); oo.append(len(cur)); cur += d; cur += bytes(len(cur) & 1)
        blocks.append(bytes(cur)); res.append(rr); off.append(oo)
    (root/'app/daten.bin').write_bytes(struct.pack('<%dH'%(len(blocks)+1), len(blocks), *map(len, blocks))+b''.join(blocks))
    out = [HEAD, '#define NUM_LEVELS    %d\n#define NUM_SIZES     %d\n\n'%(nlev, len(SCALES))]
    out.append('/* Teile von daten.bin = Ressourcen ab FIRST_RES (tools/pack_geo.py) */\n#define FIRST_RES     12\n#define NUM_RES       %d\n#define RES_TEX       0\n#define RES_LEVELS    1\n\n/* Nummern der Bilder (Index in sprRes, sprOff und sprSize) */\n'%len(blocks))
    out += ['#define SP_%-10s %d\n'%(n, i) for i, n in enumerate(names)]+['#define SP_NUM        %d\n\n'%len(names)]
    out.append('/* Die eigene Palette: 16 Reihen (Nummern CR_... in specht.c) zu 16\n * Helligkeiten; Rot, Gruen und Blau getrennt fuer RowRGB (geruest.nasm) */\n')
    out += ['const byte pal%s[256] = {\n%s\n};\n'%(c, arr(PAL[:, k], 16)) for k, c in enumerate('RGB')]
    out.append('\n/* Ersatzfarben: je Farbe zwei der 16 Standardfarben, die sich\n * schachbrettartig abwechseln */\nstatic const byte pal16[2][256] = {\n'+',\n'.join('  {\n'+arr(t, 24)+'\n  }' for t in T)+'\n};\n\n')
    tab = lambda v: ',\n'.join('  {\n'+arr(x)+'\n  }' for x in v)
    out.append('/* [szi][Bild]: in welchem Teil von daten.bin, und wo darin */\nstatic const byte sprRes[NUM_SIZES][SP_NUM] = {\n'+tab(res)+'\n};\nstatic const word sprOff[NUM_SIZES][SP_NUM] = {\n'+tab(off)+'\n};\n\n')
    out.append('/* Breite, Hoehe und Bezugspunkt */\nstatic const byte sprSize[NUM_SIZES][SP_NUM][4] = {\n')
    out.append(',\n'.join('  {\n'+',\n'.join('    '+', '.join('{%d,%d,%d,%d}'%(S[n].w, S[n].h, S[n].ax, S[n].ay) for n in names[k:k+5]) for k in range(0, len(names), 5))+'\n  }' for S in sets)+'\n};\n')
    (root/'app/bilder.h').write_text(''.join(out), newline='\n')
    print(len(names), 'Bilder,', len(blocks), 'Teile,', sum(map(len, blocks)), 'Bytes, groesster', max(map(len, blocks)))
if __name__ == '__main__': main()
