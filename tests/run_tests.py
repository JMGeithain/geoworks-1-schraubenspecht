"""python3 tests/run_tests.py specht.com specht.map daten.bin ausgabeordner [alles]
Prueft Schraubenspecht in einem 8086-Emulator; "alles" spielt jedes Brett auch
mit Bild durch (dauert lange).
 * alle 48 Loesungen; die Pruefsumme ueber alle Lagen muss dieselbe sein wie in
   der FreeGEOS-Fassung (dort tools/pruefe_level.sh)
 * Vorfuehrung mit Bild in mehreren Fenstergroessen, mit 16 und vielen Farben:
   Das schrittweise gezeichnete Bild ist immer gleich dem ganz neu gezeichneten
 * Neuzeichnen von Teilen, Maus, Tasten, Zurueck, Tipp, Bohren, Auswahl,
   Menues, Spielstand, zu wenig Speicher, wahllose Eingaben
Nebenbei: kein Schreiben an falsche Stellen, jeder Block wieder freigegeben,
Tiefe des Stapels."""
import os, random, sys, time
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from emu import *
from PIL import ImageChops
C, M, D, O = sys.argv[1:5]; FULL = 'alles' in sys.argv[5:]; os.makedirs(O, exist_ok=True)
TITLE, GAME, OVER = range(3); NONE, PT, PLEV, PWIN = range(4); TC = 'device = Basebox: 72 DPI 64K-color'
UP, DOWN, RIGHT, LEFT, ENTER, ESC, BACK, F2 = 0xff90, 0xff91, 0xff92, 0xff93, 0xff0d, 0xff1b, 0xff08, 0xff81
low = 0xffff; NO = 0xff
def new(vw=630, vh=440, tc=False, files=None, watch=True, seed=1):
    e = Emu(C, M, D, vw, vh, watch, TC if tc else 'device = VGA: 640x480 16 Farben', files); e.slept = seed; e.port = seed*7919+1; e.draw(); assert e.posted == 1 and e.b('col') == tc
    e.o = struct.unpack('<11H', e.mu.mem_read(CS*16+e.sym['_testOfs'], 22)); return e
def same(e, what):
    a = e.img.copy(); e.newimg(); m = e.mask; e.mask = None; e.draw(); e.mask = m; d = ImageChops.difference(a, e.img).getbbox()
    if d: a.save(O+'/teil.png'); e.img.save(O+'/voll.png'); raise AssertionError((what, d))
def tick(e, n=1): e.tick(n)
def planks(e):
    o = e.o; r = []
    for i in range(e.b('wd', o[9])): p = o[0]+i*o[1]; r.append((e.b('wd', p+o[2]),)+struct.unpack('<iii', e.rd('wd', 4, p+o[3])+e.rd('wd', 4, p+o[4])+e.rd('wd', 4, p+o[5])))
    return r
def has(e): return list(e.rd('wd', e.b('wd', e.o[10]), e.o[6]))
def left(e): return sum(p[0] for p in planks(e))
def sol(e): return [tuple(e.rd('sol', 3, 3*i)) for i in range(e.w('solN'))]
def pos(e, h): return e.fn('TestHoleX', h), e.fn('TestHoleY', h)
def calm(e, n=700):
    last = None
    while n:
        e.tick(); n -= 1; now = (planks(e), e.w('backT'), has(e))
        if now == last: k += 1
        else: k = 0
        last = now
        if k > 14: return
    raise AssertionError('kommt nicht zur Ruhe')
def click(e, h): e.click(*pos(e, h))
def btn(e, n): l, t, r, b = struct.unpack('<4h', e.rd('solid', 8, 8*n)); e.click((l+r)//2, (t+b)//2)
def start(e): e.tick(2); e.key(' '); assert e.b('mode') == GAME and e.b('panel') == NONE
t0 = time.time()
# ---- alle Loesungen, Pruefsumme
e = new(); e.unwatch(); chk = 0; n = 0
for L in range(48):
    e.fn('TestLevel', L)
    for a, b, l in sol(e):
        assert e.fn('TestBlocker', b) == NO, (L, a, b); r = e.fn('TestMove', a, b); assert 0 < r < 700, (L, a, b, r); assert left(e) == l; n += 1
        for on, x, y, ang in planks(e):
            if on: chk = (chk*31+x+y*7+ang) & 0xffffffff
    assert left(e) == 0
assert chk == 0x6f0931d1, hex(chk); print('48 Bretter, %d Zuege, Pruefsumme %08x wie unter FreeGEOS' % (n, chk))
# ---- Titel und erste Zuege mit der Maus
for tc in (False, True):
    e = new(tc=tc, watch=not tc); assert e.b('mode') == TITLE and e.b('panel') == PT; e.tick(30); assert e.msgs[0] == (0x41c2,0x24); same(e,'Titel'); e.img.save(O+'/titel%d.png'%tc)
    e.click(200,200); assert e.b('mode') == GAME; e.tick(3); same(e,'Anfang'); s = sol(e)
    click(e, s[0][0]); assert e.w('sel') == s[0][0]+1; e.tick(9); same(e,'schwebt'); e.key(ESC); assert e.w('sel') == 0; e.tick(4); same(e,'zurueckgedreht')
    x, y = pos(e, s[0][0]); e.run(e.vis[0xc3],True,cx=x,dx=y); e.mouse(300,200,0x20); e.tick(3); x, y = pos(e, s[0][1]); e.run(e.vis[0xc4],True,cx=x,dx=y); assert e.w('moves') == 1 and has(e)[s[0][1]]    # gezogen
    for i in range(12): e.tick(); same(e, ('fliegt', i))
    calm(e); h1 = planks(e); st = has(e); btn(e, 0); assert e.w('moves') == 0 and e.w('backT'); [(e.tick(3), same(e,'gleitet')) for i in range(6)]; assert has(e)[s[0][0]]; calm(e)
    # auf ein besetztes, ein verdecktes, das Bohrloch
    dr = e.b('wd', e.o[7]); click(e, dr); e.tick(2); same(e,'hier bohren'); assert not has(e)[dr]; btn(e, 2); assert e.b('bird') == 1; k = 0
    while e.b('bird'): e.tick(); k += 1; (k%5 or same(e,('bohrt',k))); assert k < 200
    assert e.b('wd', e.o[8]) == 1; click(e, 0); click(e, dr); assert has(e)[dr] and e.w('moves') == 1; calm(e); same(e,'im Bohrloch')
    btn(e, 1); e.tick(3); m1 = e.w('tipT'); btn(e, 1); calm(e); assert e.w('moves') == 0, e.w('moves'); btn(e, 1); assert e.w('tipT') > 100; e.tick(8); same(e,'Tipp'); e.img.save(O+'/tipp%d.png'%tc); low = min(low, e.low)
print('Maus, Zurueck, Bohren, Tipp ok  %.0f s' % (time.time()-t0))
# ---- Tasten, Auswahl, Menues
e = new(watch=False); start(e); s = sol(e)
for k in (RIGHT, DOWN, LEFT, UP, RIGHT): e.key(k); e.tick(); same(e,'Auswahl')
e.wb('cursor', s[0][0]); e.key(' '); assert e.w('sel') == s[0][0]+1; e.wb('cursor', s[0][1]); e.key(ENTER); assert e.w('moves') == 1; calm(e); e.key('z'); assert e.w('moves') == 0; calm(e); e.key(BACK)
e.key('b'); assert e.b('panel') == PLEV; e.tick(2); same(e,'Bretter'); e.img.save(O+'/bretter.png'); e.key(RIGHT); e.key(RIGHT); e.tick(); same(e,'Brett 3'); e.key(RIGHT); e.key(ENTER); assert e.b('panel') == PLEV     # Brett 4 ist noch zu
e.key(LEFT); e.key(ENTER); assert e.w('level') == 2 and e.b('panel') == NONE; e.tick(3); same(e,'Brett 3 da'); e.key('B'); e.key(ESC); assert e.b('panel') == NONE; e.tick(2); same(e,'Auswahl zu')
assert e.key('q') != 0x8000 and e.key('b',alt=True) != 0x8000 and e.key(F2) == 0x8000
for m, bit in ((0xc10,1),(0xc11,2),(0xc12,4)): o = e.b('opts'); e.menu(m); assert e.b('opts') == o^bit; e.tick(4); same(e,'Hinweis'); e.menu(m); e.tick(70); same(e,'Hinweis weg')
e.menu(0xc13); assert e.b('col') == 1; e.tick(2); same(e,'viele Farben'); e.menu(0xc13); e.tick(2); same(e,'16 Farben'); e.menu(0xc26); k = len(e.msgs); e.tick(2); assert len(e.msgs) == k+1
for m in (0xc20,0xc21,0xc22,0xc23,0xc24,0xc25): e.menu(m); e.tick(6); same(e, hex(m))
# ---- Neuzeichnen von Teilen, Fenster zu und wieder auf
for tc in (False, True):
    e = new(1012, 684, tc, watch=False); start(e); e.fn('TestLevel', 30); e.tick(4); full = e.img.copy(); r = random.Random(4)
    for i in range(40):
        l, t = r.randrange(1000), r.randrange(670); m = (l, t, min(1011, l+r.randrange(400)), min(683, t+r.randrange(300))); a = e.img.copy(); e.img.paste((255,0,255), (m[0],m[1],m[2]+1,m[3]+1)); e.mask = m; e.draw(); e.mask = None
        assert not ImageChops.difference(a, e.img).getbbox(), m
    n = len(e.blk); e.mu.mem_write(DS*16+0xAE,b'\0\0'); p = e.posted; e.tick(); assert e.posted == p and len(e.blk) == 1, len(e.blk); e.newimg(); e.draw(); assert e.posted == p+1; e.tick(2); same(e,'wieder da'); low = min(low, e.low)
print('Tasten, Menues, Teile ok  %.0f s' % (time.time()-t0))
# ---- Vorfuehrung mit Bild
sizes = [(630,440),(1012,684),(630,300),(1430,770),(1910,1010),(790,540),(400,250)]
for i, L in enumerate(range(48) if FULL else (2,9,17,23,33,41,47)):
    vw, vh = sizes[i%7]; tc = i&1; e = new(vw, vh, tc, seed=i+1); start(e); e.fn('TestLevel', L); e.tick(2); e.img.save(O+'/brett%02d.png'%(L+1)); e.key('l'); e.unwatch(); n = 0
    while e.b('mode') == GAME: e.tick(); n += 1; (n%37 or same(e,(L,n))); (n == 150 and e.img.save(O+'/spiel%02d.png'%(L+1))); assert n < 9000, L
    e.tick(80); same(e,'geschafft'); assert e.b('panel') == PWIN and e.b('stars') == 0 and e.w('moves') == e.w('solN'); e.tick(150); same(e,'Konfetti weg'); print('Brett %2d  %4dx%-4d %s Farben  %4.0f s Spielzeit' % (L+1, vw, vh, 'viele' if tc else '16', n/30))
# ---- selbst gewinnen: drei Sterne, naechstes Brett, Spielstand
e = new(); start(e); e.unwatch()
for a, b, l in sol(e): click(e, a); e.tick(); click(e, b); calm(e)
e.tick(80); assert e.b('mode') == OVER and e.b('panel') == PWIN and e.b('stars') == 3; same(e,'gewonnen'); e.img.save(O+'/geschafft.png'); e.key(' '); assert e.w('level') == 1; e.key('t'); e.detach(); sv = e.files['SPECHT.SAV']
f = new(files=dict(e.files)); assert f.w('level') == 1 and f.b('save',2) == 3 and not f.b('opts') & 1; g = new(files={'SPECHT.SAV': b'Unsinn'*20}); assert g.w('level') == 0
# ---- Fenstergroesse mitten im Flug, dann wahllose Eingaben
for seed in range(12 if FULL else 5):
    r = random.Random(seed); e = new(*sizes[seed%7], tc=seed&1, seed=seed+9); start(e); e.fn('TestLevel', r.randrange(48))
    for n in range(260):
        q = r.random()
        if q < .5: click(e, r.randrange(e.b('wd', e.o[10])))
        elif q < .56: btn(e, r.randrange(4))
        elif q < .62: e.key(r.choice((UP,DOWN,LEFT,RIGHT,' ','z','h','d','l','n','b',ESC)))
        elif q < .64: e.click(r.randrange(e.vw), r.randrange(e.vh))
        elif q < .65: e.vw, e.vh = sizes[r.randrange(7)]; e.newimg(); e.draw(); e.tick()
        e.tick(r.randrange(1,9))
        if n%6 == 0: same(e, (seed, n))
    low = min(low, e.low); print('wahllos', seed, 'ok')
# ---- zu wenig Speicher: es darf nur nichts zu sehen sein
e = Emu(C, M, D, ini=TC); e.nomem = True; e.draw(); e.tick(20); e.key(' '); click(e,0) if 0 else None; e.tick(5); e.nomem = False; e.tick(3); same(e,'Speicher wieder da'); print('wenig Speicher ok')
print('Stapel: hoechstens %d Bytes' % (0xFF00-low)); print('alles ok  %.0f s' % (time.time()-t0))
