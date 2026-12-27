"""Laesst Schraubenspecht in einem 8086-Emulator (unicorn) laufen und zeichnet
die GEOS-Aufrufe nach. Nach dem Muster aus Wuerfelglueck 1.1.

Speicherbloecke werden wie bei GEOS gesperrt: Schreiben ist nur in gesperrte
erlaubt, und eine freigegebene Ressource wird sofort mit Unsinn gefuellt."""
import re, struct
from unicorn import *
from unicorn.x86_const import *
from PIL import Image, ImageDraw, ImageFont
CS, DS, SS = 0x1000, 0x3000, 0x2000; HEAP, HEAPEND = 0x4000, 0xA000; SLOT = 0xA000; NSLOT = 8; RES0 = 0x200
PAL = [(0,0,0),(0,0,170),(0,170,0),(0,170,170),(170,0,0),(170,0,170),(170,85,0),(170,170,170),
       (85,85,85),(85,85,255),(85,255,85),(85,255,255),(255,85,85),(255,85,255),(255,255,85),(255,255,255)]
R = {n: globals()['UC_X86_REG_'+n.upper()] for n in ('ax','bx','cx','dx','si','di','bp','sp','ds','es','cs','ss','eflags')}
VARS = 'mode panel wd level moves sel solN sol histN backT col opts save W H sz solid bird full show stars pick fallEnd worm cursor tipT msg clock'.split()
s16 = lambda v: v-65536 if v > 32767 else v
class Emu:
    def __init__(self, com, mapf, daten, vw=630, vh=440, watch=True, ini='device = VGA', files=None):
        self.vw, self.vh = vw, vh; txt = open(mapf).read()
        self.sym = {m[2]: int(m[1],16) for m in re.finditer(r'^0000:([0-9a-f]{4})[*+ ]\s+(\S+)', txt, re.M)}
        size = int(re.search(r'Memory size:\s+([0-9a-f]+)', txt)[1], 16); code = open(com,'rb').read(); self.size = size
        def words(mark, n):
            p = code.index(mark)+len(mark); k = struct.unpack_from('<H', code, p)[0]; return struct.unpack_from('<%dH'%(k*n), code, p+2)
        t = words(b'GEOMETHO', 2); self.proc = dict(zip(t[::2], t[1::2]))
        t = words(b'G1VISCLS', 2); self.vis = dict(zip(t[:len(t)//2], t[len(t)//2:]))
        self.var = dict(zip(VARS, struct.unpack_from('<%dH'%len(VARS), code, self.sym['_testTab'])))
        mu = self.mu = Uc(UC_ARCH_X86, UC_MODE_16); mu.mem_map(0, 0x110000); mu.mem_write(0, b'\xcb'*0x240); mu.mem_write(CS*16, code)
        self.files = files if files is not None else {}; self.files['GEOS.INI'] = ('[ui]\r\nx = 64K\r\n;[screen 0]\r\n;device = 64K\r\n[screen 0]\r\n'+ini+'\r\n').encode(); self.wild = []; self.blk = {}; self.locks = {}; self.free = HEAP; self.slots = [None]*NSLOT; self.pushed = 0; self.mask = None; self.nomem = False; self.pix = 0
        d = open(daten,'rb').read(); n, = struct.unpack_from('<H', d); p = 2+2*n; self.res = []
        for s in struct.unpack_from('<%dH'%n, d, 2): self.res.append(d[p:p+s]); p += s
        self.wild = []; self.msgs = []; self.fonts = {}; self.area = self.text = 0; self.font = None
        self.posted = self.slept = self.ndraw = 0; self.fh = None; self.low = 0xFF00; self.port = 1; self.calls = 0
        self.newimg()
        mu.hook_add(UC_HOOK_INSN, lambda uc,p,s,v,u: None, None, 1, 0, UC_X86_INS_OUT)
        def inp(uc,p,s,u): self.port = self.port*1103515245+12345 & 0x7fffffff; return self.port>>16 & 255
        mu.hook_add(UC_HOOK_INSN, inp, None, 1, 0, UC_X86_INS_IN)
        mu.hook_add(UC_HOOK_CODE, self.kernel, begin=0, end=0x23f)
        lo = CS*16+self.sym['_KAreaColor']; dat = CS*16+int(re.search(r'^CONST2\s.*?([0-9a-f]{4}):([0-9a-f]{4})', txt, re.M)[1],16)*16
        self.okr = (0,0)                        # zuletzt getroffener Block
        def wr(uc, acc, a, n, val, u):
            lo, hi = self.okr
            if lo <= a and a+n <= hi: return
            if SS*16 <= a < SS*16+0x10000: self.low = min(self.low, a-SS*16); ok = a >= SS*16+0xF000
            else:
                ok = DS*16+0xAE <= a < DS*16+0xD0 or dat <= a < CS*16+size
                for h,(s,z) in self.blk.items():
                    if self.locks.get(h) and s*16 <= a and a+n <= s*16+z: self.okr = (s*16, s*16+z); return
            if not ok: self.wild.append((hex(self.g('cs')), hex(uc.reg_read(UC_X86_REG_IP)), hex(a)))
        self.watch = mu.hook_add(UC_HOOK_MEM_WRITE, wr) if watch else None
    def unwatch(self): self.mu.hook_del(self.watch); self.watch = None     # schneller
    def paste(self, im, x, y):
        if self.mask: l,t,r,b = self.mask; c = (max(0,l-x),max(0,t-y),min(im.width,r+1-x),min(im.height,b+1-y)); x += c[0]; y += c[1]; im = im.crop(c) if c[2] > c[0] and c[3] > c[1] else None
        if im: self.img.paste(im,(x,y))
    def newimg(self): self.img = Image.new('RGB',(self.vw,self.vh),'white'); self.d = ImageDraw.Draw(self.img); self.d.fontmode = '1'
    def g(self, r): return self.mu.reg_read(R[r])
    def s(self, r, v): self.mu.reg_write(R[r], v)
    def cf(self, v): self.s('eflags', self.g('eflags') & ~1 | v)
    def rd(self, n, k, o=0): return bytes(self.mu.mem_read(CS*16+self.var[n]+o, k))
    def b(self, n, o=0): return self.rd(n,1,o)[0]
    def w(self, n, o=0): return s16(int.from_bytes(self.rd(n,2,o),'little'))
    def wb(self, n, v, o=0): self.mu.mem_write(CS*16+self.var[n]+o, bytes([v]))
    def zstr(self, seg, off): return bytes(self.mu.mem_read(seg*16+off,40)).split(b'\0')[0].decode()
    def kernel(self, uc, n, size, ud):
        g = self.g; self.calls += 1
        if n == 0:
            z = g('ax'); assert g('cx') == 0x10; k = z+15 >> 4
            for s in range(HEAP, HEAPEND-k, 16):
                if all(s+k <= q or q+(y+15 >> 4) <= s for q,y in self.blk.values()): break
            else: raise MemoryError
            if self.nomem: self.cf(1); self.s('bx',0xdead); return
            h = 0x500+len(self.blk); h = next(v for v in range(0x500,0x600) if v not in self.blk); self.blk[h] = (s,z); self.locks[h] = 0; uc.mem_write(s*16, b'\xa5'*z); self.s('bx',h); self.cf(0)
        elif n == 2: h = g('bx'); assert self.locks.pop(h) == 0; del self.blk[h]
        elif n == 5: h = g('bx'); self.locks[h] += 1; self.s('ax', self.blk[h][0])
        elif n == 6:
            h = g('bx')
            if h >= 0x500: assert self.locks[h] > 0; self.locks[h] -= 1; self.okr = (0,0)
            else: k = self.slots.index(h); self.slots[k] = None; uc.mem_write((SLOT+k*0x800)*16, b'\xa5'*0x7000)
        elif n == 491:
            h = g('bx'); k = self.slots.index(None); self.slots[k] = h; d = self.res[h-RES0-12]; uc.mem_write((SLOT+k*0x800)*16, d); self.s('ax', SLOT+k*0x800); self.locked = max(getattr(self,'locked',0), k)
        elif n == 73: self.pushed += 1
        elif n == 74: self.pushed -= 1
        elif n == 76: self.cf(0)
        elif n == 54: self.cf(0)
        elif n == 441:
            m = self.mask or (0,0,self.vw-1,self.vh-1); [self.s(r,v&0xffff) for r,v in zip(('ax','bx','cx','dx'),m)]; self.cf(0)
        elif n == 150: self.s('bx',RES0+g('bx'))
        elif n == 169:
            if g('ax') == 0x2063: self.s('bp',0x55)
            elif g('ax') == 0x0c30: self.posted += 1
            else: self.msgs.append((g('ax'),g('si')))
        elif n == 184:
            assert 1 <= g('ax') <= 3; self.slept += g('ax'); uc.mem_write(0x46c,(int(self.slept*18.2/60)&0xffff).to_bytes(2,'little'))
        elif n == 440: self.s('ax',0); self.s('bx',0); self.s('cx',self.vw-1); self.s('dx',self.vh-1)
        elif n == 355: self.area = g('ax')&255; assert self.area < 16
        elif n == 359: self.text = g('ax')&255; assert self.text < 16
        elif n == 366: self.font = g('dx'); assert self.font in (10,12,14,18)
        elif n == 336:
            assert g('di') == 0x55; x0,y0,x1,y1 = map(s16,(g('ax'),g('bx'),g('cx'),g('dx'))); assert x1 >= x0 and y1 >= y0
            m = self.mask or (0,0,self.vw,self.vh); x0,y0,x1,y1 = max(x0,m[0]),max(y0,m[1]),min(x1,m[2]),min(y1,m[3])
            if x1 >= x0 and y1 >= y0: self.d.rectangle([x0,y0,x1,y1], fill=PAL[self.area])
        elif n == 330:
            assert g('di') == 0x55; raw = bytes(uc.mem_read(g('ds')*16+g('si'),g('cx'))); assert min(raw) >= 32
            x = s16(g('ax')); f = self.fonts.setdefault(self.font, ImageFont.truetype('DejaVuSans.ttf', round(self.font*.85)))
            for ch,c in zip(raw.decode('mac_roman'),raw):
                self.d.text((x,s16(g('bx'))),ch,fill=PAL[self.text],font=f); x += self.mu.mem_read(CS*16+self.sym['_bw%d'%self.font]+c-32,1)[0]
        elif n == 326:
            assert g('di') == 0x55; self.ndraw += 1; p = g('ds')*16+g('si'); w,h = struct.unpack('<HH',uc.mem_read(p,4)); x,y = s16(g('ax')),s16(g('bx')); typ = bytes(uc.mem_read(p+4,2)); self.pix += w*h
            assert any(self.locks[q] and s == g('ds') for q,(s,z) in self.blk.items()) and w and h
            if typ == b'\0\1':
                assert w%2 == 0 and w*h <= 44000 and x%2 == 0, (w,h,x)
                px = bytes(uc.mem_read(p+6,w//2*h)); q = bytearray(w*h); q[::2] = bytes(v>>4 for v in px); q[1::2] = bytes(v&15 for v in px)
                im = Image.frombytes('P',(w,h),bytes(q)); im.putpalette(sum(PAL,())); im = im.convert('RGB')
            else: assert typ == b'\0\3' and w*h <= 10000; im = Image.frombytes('RGB',(w,h),bytes(uc.mem_read(p+6,w*h*3)))
            self.paste(im,x,y)
        elif n in (52,53):
            self.fh = self.zstr(g('ds'),g('dx'))
            if n == 53: self.files[self.fh] = b''
            self.cf(0 if self.fh in self.files else 1); self.s('ax',5)
        elif n == 58: k = g('cx'); d = self.files[self.fh][:k]; uc.mem_write(g('ds')*16+g('dx'),d); self.s('cx',len(d)); self.cf(len(d) < k and self.fh == 'GEOS.INI')
        elif n == 59: self.files[self.fh] = bytes(uc.mem_read(g('ds')*16+g('dx'),g('cx'))); self.cf(0)
        elif n == 223: raise AssertionError(n)
        # wie der echte Kernel: was nicht versprochen ist, geht verloren
        if n in (355,359,366,362,336,330,326):
            for r in ('ax','bx','cx','dx','si','es'): self.s(r,0xdead)
    def run(self, off, far, **regs):
        mu = self.mu; sp = 0xFF00
        for r,v in (('cs',CS),('ss',SS),('ds',DS),('es',DS),('sp',sp)): self.s(r,v)
        mu.mem_write(SS*16+sp, (0xFFF8).to_bytes(2,'little')+CS.to_bytes(2,'little'))
        for r,v in regs.items(): self.s(r,v)
        mu.emu_start(CS*16+off, CS*16+0xFFF8)
        assert self.g('sp') == sp+(4 if far else 2), hex(off)
        assert not self.wild, self.wild[:5]; assert not any(self.locks.values()) and not any(self.slots) and not self.pushed, 'nicht freigegeben'
    def fn(self, name, *args):
        """C-Funktion (__cdecl) direkt aufrufen"""
        a = b''.join((v&0xffff).to_bytes(2,'little') for v in args); self.mu.mem_write(SS*16+0xFF02, a); mu = self.mu
        for r,v in (('cs',CS),('ss',SS),('ds',CS),('es',CS),('sp',0xFF00)): self.s(r,v)
        mu.mem_write(SS*16+0xFF00,(0xFFF8).to_bytes(2,'little')); mu.emu_start(CS*16+self.sym['_'+name],CS*16+0xFFF8)
        assert not self.wild, self.wild[:5]; assert not any(self.locks.values()) and not any(self.slots); return self.g('ax')
    def draw(self): self.run(self.vis[0x2071],True,bp=0x55)
    def tick(self, n=1):
        for _ in range(n): self.run(self.proc[0x0c30],True)
    def key(self, k, up=False, first=True, alt=False):
        c = ord(k) if isinstance(k,str) else k
        self.run(self.vis[0x7b],True,cx=c,dx=(1 if up else 4 if first else 2)|(0x8000 if alt else 0)); return self.g('ax')
    def type(self, s):
        for c in s.encode('mac_roman'): self.key(c)
    def click(self, x, y): self.run(self.vis[0xc3],True,cx=x&0xffff,dx=y&0xffff); self.run(self.vis[0xc4],True,cx=x&0xffff,dx=y&0xffff)
    def mouse(self, x, y, bp=0): self.run(self.vis[0x7a],True,cx=x&0xffff,dx=y&0xffff,bp=bp)
    def menu(self, msg): self.run(self.vis[msg],True)
    def detach(self): self.run(self.proc[5],True)
