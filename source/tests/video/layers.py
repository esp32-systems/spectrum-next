# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      layers.py
#       Purpose :   Test the layers and the mixer, by random scenes and a model of the rules
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 layers.py [scenes] [first]
#
#       Each scene has random memory, palettes, sprites and registers. Some lines of what the emulator
#       draws are compared with the model here, which works a pixel at a time straight from the FPGA
#       source's equations, not the way next_layers.c does.
#

import sys,os,time,random,subprocess
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import control

NEXT = os.path.join(HERE,"..","..","..","build","next")
LINES = [ 8,31,32,33,47,100,127,128,160,201,223,224,240,247 ]                       # Of 256 : the display has 8 to 247

def signed(v,bits): return v - (1 << bits) if v & (1 << (bits - 1)) else v
def nine(v): return (v << 1) | (1 if v & 3 else 0)

class Scene(object):
    def __init__(self,seed):
        r = self.r = random.Random(seed)
        self.few = r.random() < 0.7                                                 # Few colours : more is transparent
        def data(n):
            if self.few: return bytes(r.choice(self.some) for i in range(n))
            return r.randbytes(n)
        self.some = [ r.randrange(256) for i in range(10) ] + [ 0,0x33 ]
        self.bank5,self.bank7 = data(0x4000),data(0x2000)
        self.layer2 = data(0x14000)
        self.patterns = data(0x4000)
        self.palettes = [ [ r.randrange(512) | (r.randrange(8) << 9 if p in (1,5) and r.random() < 0.2 else 0) for i in range(256) ] for p in range(8) ]
        order = seed % 8
        n = self.nr = {}
        n[0x14] = r.randrange(256)
        for p in self.palettes:
            for i in range(256):
                if r.random() < 0.25: p[i] = (p[i] & 0x600) | (n[0x14] << 1) | r.randrange(2)
        def chance(p,bit): return bit if r.random() < p else 0
        n[0x15] = chance(0.2,0x80) | chance(0.5,0x40) | chance(0.4,0x20) | (order << 2) | chance(0.7,2) | chance(0.85,1)
        n[0x12] = 9
        n[0x16] = r.choice([ 0,r.randrange(256) ]);n[0x17] = r.choice([ 0,r.randrange(192) ])
        n[0x70] = r.choice([ 0,0,0x10,0x10,0x20 ]) | r.choice([ 0,r.randrange(16) ])
        n[0x71] = r.randrange(2) if n[0x70] & 0x30 and n[0x16] < 64 else 0
        n[0x26] = r.choice([ 0,r.randrange(256) ]);n[0x27] = r.choice([ 0,r.randrange(192) ])
        n[0x32] = r.randrange(256);n[0x33] = r.randrange(192)
        wide = chance(0.3,0x40);scroll = r.choice([ 0,r.randrange(640 if wide else 320) ])
        n[0x2F] = scroll >> 8;n[0x30] = scroll & 255;n[0x31] = r.choice([ 0,r.randrange(256) ])
        n[0x42] = r.choice([ 7,15,1,0x3F,0xFF,0x35,0 ])
        n[0x43] = r.randrange(8) << 1 | chance(0.25,1)
        n[0x4A] = r.randrange(256);n[0x4B] = r.choice(self.some);n[0x4C] = r.choice(self.some) & 15
        n[0x68] = chance(0.1,0x80) | (r.randrange(4) << 5) | chance(0.15,4) | chance(0.2,1)
        self.ulaPlus = r.random() < 0.2
        n[0x6A] = chance(0.5,0x20) | chance(0.3,0x10) | r.randrange(16)
        n[0x6B] = chance(0.7,0x80) | wide | chance(0.3,0x20) | chance(0.5,0x10) | chance(0.25,8) | chance(0.3,2) | chance(0.3,1)
        n[0x6C] = r.randrange(256);n[0x6E] = r.randrange(64) | chance(0.1,0x80);n[0x6F] = r.randrange(64)
        self.layer2On = r.random() < 0.8
        self.ff = r.choice([ 0,0,0,1,2,6 ]) | (r.randrange(8) << 3)
        self.fe = r.randrange(8)
        self.shadow = r.random() < 0.15
        def clip(xs,ys):
            if r.random() < 0.6: return [ 0,xs,0,ys ]
            return sorted(r.randrange(xs + 1) for i in range(2)) + sorted(r.randrange(ys + 1) for i in range(2))
        big = n[0x70] & 0x30
        self.clips = [ clip(159 if big else 255,255 if big else 191),clip(159 if n[0x15] & 2 else 255,255 if n[0x15] & 2 else 191),
                       clip(255,191),clip(159,255) ]
        self.sprites = []
        for i in range(128):
            s = [ r.randrange(256) for k in range(5) ]
            if r.random() < 0.5: s[3] &= 0x7F
            if r.random() < 0.6: s[2] &= 0xFE
            if s[3] & 0x40 and s[4] & 0xC0 != 0x40 and r.random() < 0.7: s[4] &= 0xFE
            self.sprites.append(s)

    def send(self,link):
        def reg(n,v): link.Command("NEXTREG","%X" % n,"%X" % v)
        def out(p,v): link.Command("OUT","%X" % p,"%X" % v)
        def many(p,data):
            for i in range(0,len(data),4096): link.Command("OUT","%X" % p,bytes(data[i:i + 4096]).hex())
        reg(0x15,0);reg(0x6B,0);reg(0x08,0x4C);out(0x123B,0)
        out(0xFF3B,0)
        reg(0x56,0);reg(0x57,1)
        for base,data in ((10,self.bank5),(14,self.bank7),(18,self.layer2)):
            for i in range(0,len(data),0x2000):
                reg(0x57,base + i // 0x2000)
                control.WriteMemory(link,0xE000,data[i:i + 0x2000])
        for p in range(8):
            reg(0x43,p << 4);reg(0x40,0)
            out(0x243B,0x44)
            many(0x253B,[ b for v in self.palettes[p] for b in ((v >> 1) & 0xFF,(v & 1) | ((v >> 9) & 3) << 6) ])
        out(0x303B,0)
        many(0x5B,self.patterns)
        many(0x57,[ b for s in self.sprites for b in s[:5 if s[3] & 0x40 else 4] ])
        reg(0x1C,15)
        for i in range(4):
            for v in self.clips[i]: reg(0x18 + i,v)
        for n,v in self.nr.items(): reg(n,v)
        out(0xBF3B,0x40);out(0xFF3B,1 if self.ulaPlus else 0)
        out(0x7FFD,8 if self.shadow else 0);out(0xFF,self.ff);out(0x123B,2 if self.layer2On else 0);out(0xFE,self.fe)
        link.Command("RUN","2")
        control.WaitFrames(link,10)

    #
    #       The model. Each gives (colour, transparent, and more), for a half pixel h (0-639) of line y.
    #
    def pal(self,p,i): return self.palettes[p][i & 255]
    def clear(self,c): return ((c & 511) >> 1) == self.nr[0x14]

    def ula(self,h,y):
        n = self.nr;x,vc = (h >> 1) - 32,y - 32
        mode = 0 if self.shadow else self.ff & 7
        border = vc < 0 or vc >= 192 or x < 0 or x >= 256
        tmx = 0x40 | ((~(self.ff >> 3) & 7) << 3) | ((self.ff >> 3) & 7)
        c = self.clips[2]
        inside = not border and c[0] <= x <= c[1] and c[2] <= vc <= c[3]
        memory = self.bank7 if self.shadow else self.bank5
        table = 4 if n[0x43] & 2 else 0
        plus,ulaNext = self.ulaPlus,n[0x43] & 1
        if n[0x15] & 0x80 and inside:
            lx = (x + n[0x32]) & 255;ly = vc + n[0x33]
            if ly >= 192: ly -= 192
            if n[0x6A] & 0x20:
                b = self.bank5[(((mode & 1) ^ ((n[0x6A] >> 4) & 1)) << 13) | ((ly >> 1) << 6) | (lx >> 2)]
                v = b & 15 if lx & 2 else b >> 4
                hi = 0xC | (n[0x6A] & 3) if plus and not ulaNext else n[0x6A] & 15
                e = hi << 4 | v
            else:
                b = self.bank5[((ly >> 1) << 7 | lx >> 1) + (0x800 if ly >= 96 else 0)]
                e = ((((b >> 4) + n[0x6A]) & 15) << 4) | (b & 15)
            colour = self.pal(table,e) & 511
            return colour,self.clear(colour),False
        ink = 0
        if border: attr = tmx if mode & 4 else (self.fe << 3 | self.fe)
        else:
            sx = (h - 64 + n[0x26] * 2 + (1 if n[0x68] & 4 else 0)) & 511;sy = (vc + n[0x27]) % 192
            row = (sy & 0xC0) << 5 | (sy & 7) << 8 | (sy & 0x38) << 2
            col = sx >> 4;second = 0x2000 if mode & 1 else 0
            pb = memory[second + row + col]
            ab = memory[0x2000 + row + col] if mode & 2 else memory[second + 0x1800 + (sy >> 3) * 32 + col]
            if mode & 4: attr = tmx;ink = ((ab if sx & 8 else pb) >> (7 - (sx & 7))) & 1
            else: attr = ab;ink = (pb >> (7 - ((sx >> 1) & 7))) & 1
            if attr & 0x80 and self.flash and not ulaNext and not plus: ink ^= 1
        fall = False
        if ulaNext:
            f = n[0x42]
            if border: e = 0x80 | (attr >> 3) & 7;fall = f == 0xFF
            elif ink: e = attr & f
            elif f in (1,3,7,15,31,63,127): e = 0x80 | attr >> bin(f).count("1")
            else: e = 0;fall = True
        else:
            low = attr & 7 if ink else (attr >> 3) & 7
            if plus: e = 0xC0 | (attr >> 6) << 4 | (8 if mode & 4 or not ink else 0) | low
            else: e = (0 if ink else 16) | (8 if attr & 0x40 else 0) | low
        colour = nine(n[0x4A]) if fall else self.pal(table,e) & 511
        return colour,self.clear(colour) or not (border or inside),border

    def tile(self,h,y):
        n = self.nr;k = n[0x6B];x = h >> 1;c = self.clips[3]
        wide = k & 0x40;cols = 80 if wide else 40
        def byte(base,a):
            a = (((base & 63) << 8) + a) & 0x3FFF
            return (self.bank7[a] if a < 0x2000 else 0) if base & 0x80 else self.bank5[a]
        px = ((h if wide else x) + (n[0x2F] << 8 | n[0x30])) % (cols * 8);py = (y + n[0x31]) & 255
        at = (py >> 3) * cols + (px >> 3)
        if k & 0x20: t,f = byte(n[0x6E],at),n[0x6C]
        else: t,f = byte(n[0x6E],at * 2),byte(n[0x6E],at * 2 + 1)
        if k & 2: t |= (f & 1) << 8
        below = bool((f & 1 or k & 2) and not k & 1)
        table = 7 if k & 0x10 else 3
        inside = c[0] * 2 <= x <= c[1] * 2 + 1 and c[2] <= y <= c[3]
        if k & 8:
            colour = self.pal(table,(f & 0xFE) | (byte(n[0x6F],t * 8 + (py & 7)) >> (7 - (px & 7))) & 1) & 511
            return colour,not inside or self.clear(colour),below
        ex,ey = px & 7,py & 7
        if bool(f & 8) != bool(f & 2): ex = 7 - ex
        if f & 4: ey = 7 - ey
        if f & 2: ex,ey = ey,ex
        b = byte(n[0x6F],t * 32 + ey * 4 + (ex >> 1));v = b & 15 if ex & 1 else b >> 4
        return self.pal(table,(f & 0xF0) | v) & 511,not inside or v == n[0x4C],below

    def two(self,h,y):
        n = self.nr;res = (n[0x70] >> 4) & 3;c = self.clips[0];x = h >> 1
        scroll = n[0x16] | n[0x71] << 8
        if res == 0:
            x -= 32;y -= 32
            if not (0 <= x < 256 and 0 <= y < 192 and c[0] <= x <= c[1] and c[2] <= y <= c[3]): return 0,True,False
            v = self.layer2[((y + n[0x17]) % 192) << 8 | (x + scroll) & 255]
        else:
            if not (c[0] * 2 <= x <= c[1] * 2 + 1 and c[2] <= y <= c[3]): return 0,True,False
            v = self.layer2[((x + scroll) % 320) << 8 | (y + n[0x17]) & 255]
            if res == 2: v = v & 15 if h & 1 else v >> 4
        colour = self.pal(5 if n[0x43] & 4 else 1,(((v >> 4) + n[0x70]) & 15) << 4 | v & 15)
        t = self.clear(colour)
        return colour & 511,t,bool(colour & 0x400) and not t

    def spriteLine(self,y):
        n = self.nr;line = [ None ] * 320;time = self.lineTicks - 128
        first = n[0x15] & 0x40;a = None
        for s in self.sprites:
            time -= 1
            if time < 0: break
            ext = s[3] & 0x40;rel = ext and s[4] >> 6 == 1
            s4 = s[4] if ext else 0
            pat = (s[3] & 63) << 1;xm,ym,rot = bool(s[2] & 8),bool(s[2] & 4),bool(s[2] & 2)
            xs,ys = (s4 >> 3) & 3,(s4 >> 1) & 3;off = s[2] >> 4;vis = bool(s[3] & 0x80)
            if not rel:
                h4 = bool(s4 & 0x80);pat |= (s4 >> 6 & 1) if h4 else 0
                x,top = s[0] | (s[2] & 1) << 8,s[1] | (s4 & 1) << 8
                u = bool(s4 & 0x20)
                a = dict(vis = vis,h4 = h4,x = x,y = top,pat = pat,off = off,u = u,rot = u and rot,xm = u and xm,ym = u and ym,
                         xs = xs if u else 0,ys = ys if u else 0)
            else:
                if a is None or not a["vis"]: vis = False
                if a is None: continue
                h4 = a["h4"];pat |= (s4 >> 5 & 1) if h4 else 0
                if s4 & 1: pat = (pat + a["pat"]) & 127
                dx,dy = (s[1],s[0]) if a["rot"] else (s[0],s[1])
                if a["rot"] != a["xm"]: dx = -dx & 255
                if a["ym"]: dy = -dy & 255
                x,top = (a["x"] + (signed(dx,8) << a["xs"])) & 511,(a["y"] + (signed(dy,8) << a["ys"])) & 511
                if s[2] & 1: off = (off + a["off"]) & 15
                if a["u"]:
                    if a["rot"]: xm,ym = ym != rot,xm != rot
                    xm,ym,rot = xm != a["xm"],ym != a["ym"],rot != a["rot"]
                    xs,ys = a["xs"],a["ys"]
            dyy = signed((y - top) & 511,9) >> ys
            if not vis or not 0 <= dyy <= 15: continue
            row = 15 - dyy if ym else dyy;back = xm != rot
            for i in range(16 << xs):
                at = (x + i) & 511;wrap = (0x1F << xs) & 0x1F
                if at >= 320 and (at >> 4) & wrap != wrap: break
                time -= 1
                if time < 0: break
                col = i >> xs
                if back: col = 15 - col
                px,py = (row,col) if rot else (col,row)
                if h4:
                    b = self.patterns[(pat >> 1) << 8 | (pat & 1) << 7 | py * 8 + (px >> 1)]
                    v = b & 15 if px & 1 else b >> 4
                    if v == n[0x4B] & 15: continue
                    v |= off << 4
                else:
                    v = self.patterns[(pat >> 1) << 8 | py * 16 + px]
                    if v == n[0x4B]: continue
                    v = (((v >> 4) + off) & 15) << 4 | v & 15
                if at < 320 and not (first and line[at] is not None): line[at] = v
            if time < 0: break
        c = self.clips[1];x1,x2,y1,y2 = 0,319,0,255
        if not n[0x15] & 2: x1,x2,y1,y2 = c[0] + 32,c[1] + 32,c[2] + 32,min(223,c[3] + 32)
        elif n[0x15] & 0x20: x1,x2,y1,y2 = c[0] * 2,c[1] * 2 + 1,c[2],c[3]
        if not n[0x15] & 1: return [ None ] * 320
        return [ v if x1 <= x <= x2 and y1 <= y <= y2 else None for x,v in enumerate(line) ]

    def mix(self,h,y,sprites):
        n = self.nr;order = (n[0x15] >> 2) & 7
        ur,ut0,border = self.ula(h,y);on = not n[0x68] & 0x80
        ut = ut0 or not on;u = 0 if ut else ur
        tr,tt,below = self.tile(h,y) if n[0x6B] & 0x80 else (0,True,not n[0x6B] & 1)
        t = 0 if tt else tr
        l,lt,lp = self.two(h,y) if self.layer2On else (0,True,False)
        if lt: l = 0
        sv = sprites[h >> 1];st = sv is None
        s = 0 if st else self.pal(6 if n[0x43] & 8 else 2,sv) & 511
        if n[0x68] & 1 and on and n[0x6B] & 0x80: ft = ut or tt;f = 0 if ft else u & t
        else: ft = ut and tt;f = t if not tt and (not below or ut) else u
        fallback = nine(n[0x4A])
        if order < 6:
            uSeen = not ft and not (order >= 3 and border and tt and not st)
            layers = { "S":(not st,s),"L":(not lt,l),"U":(uSeen,f) }
            if lp: return l
            for k in ("SLU","LSU","SUL","LUS","USL","ULS")[order]:
                if layers[k][0]: return layers[k][1]
            return fallback
        how = (n[0x68] >> 5) & 3
        if how == 0: m,mt = (0 if ut0 else ur),ut0;top,bot = (tt or below,t),(tt or not below,t)
        elif how == 2: m,mt = f,ft;top = bot = (True,0)
        elif how == 3: m,mt = t,tt;top,bot = (ut or not below,u),(ut or below,u)
        else:
            m,mt = 0,True
            top,bot = ((ut,u),(tt,t)) if below else ((tt,t),(ut,u))
        if mt: m = 0
        out = 0
        for sh in (6,3,0):
            v = ((l >> sh) & 7) + ((m >> sh) & 7)
            if order == 7 and not mt: v = 0 if v <= 4 else 7 if v >= 12 else v - 5
            out |= min(v,7) << sh
        if lp: return out
        if not top[0]: return top[1]
        if not st: return s
        if not bot[0]: return bot[1]
        return out if not lt else fallback

def check(link,seed):
    scene = Scene(seed)
    scene.lineTicks = 456 * 4
    scene.send(link)
    frames = int(link.Command("STATUS").split()[2],16)
    scene.flash = bool((frames - 1) & 16)
    wrong = 0
    for y in LINES:
        shown = y - 8
        reply = ""
        k = shown * 3
        while True:                                                                 # (= is the same as the line above)
            reply = link.Command("LINE","%X" % k)
            if reply != "=": break
            k -= 1
        row = b"".join(bytes.fromhex(reply[i + 3:i + 9]) * int(reply[i:i + 3],16) for i in range(0,len(reply),9))
        sprites = scene.spriteLine(y)
        for h in range(640):
            at = (160 + (h >> 1) * 3 + (h & 1) * 2) * 3
            v = scene.mix(h,y,sprites)
            want = bytes(((v >> s) & 7) * 255 // 7 for s in (6,3,0))
            if row[at:at + 3] != want:
                if wrong == 0:
                    n = scene.nr
                    print("  Scene %d, line %d, half pixel %d is %s, should be %s ; 15=%02X 68=%02X 6B=%02X 70=%02X 43=%02X FF=%02X ula %s tile %s l2 %s sprite %s" %
                        (seed,y,h,row[at:at + 3].hex(),want.hex(),n[0x15],n[0x68],n[0x6B],n[0x70],n[0x43],scene.ff,
                         scene.ula(h,y),scene.tile(h,y),scene.two(h,y),sprites[h >> 1]))
                wrong += 1
    return wrong

def worker(seeds,port):
    process = subprocess.Popen([ NEXT,"-headless","-control",str(port) ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        time.sleep(1)
        link = control.Link("tcp:localhost:%d" % port)
        link.Command("PAUSE")
        for r,v in ((3,0xB3),(7,3),(0x22,4),(0x82,0xFF),(0x83,0xFE)): link.Command("NEXTREG","%X" % r,"%X" % v)
        link.Command("POKE","8000","18FE");link.Command("SETREG","PC","8000")
        bad = [ s for s in seeds if check(link,s) ]
        link.Close()
        return bad
    finally:
        process.terminate();process.wait()

def main(args):
    count = int(args[0]) if args else 48
    first = int(args[1]) if len(args) > 1 else 0
    from multiprocessing import Pool
    jobs = [ (range(first + i,first + count,6),6570 + i) for i in range(6) ]
    with Pool(6) as pool: bad = sum(pool.starmap(worker,jobs),[])
    print("Layers : %d scenes, %d wrong %s" % (count,len(bad),sorted(bad) if bad else ""))
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
