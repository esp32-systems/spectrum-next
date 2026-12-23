# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      z80n.py
#       Purpose :   Test the Z80N's own instructions.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 z80n.py [nomame]
#
#       Makes a program that runs each instruction on many registers, some random and some not, and
#       keeps what they are afterwards. It is run here and in MAME, and both are compared with a
#       model of each instruction, below. That was written from the FPGA source, not from
#       z80gen.py : where all three agree, it is right.
#

import sys,os,random,subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import mamecompare

BUILD = os.path.join(HERE,"build")
FC,FN,FP,FX,FH,FY,FZ,FS = 1,2,4,8,16,32,64,128
RESULTS,AREA,SOURCE = 0xC000,0xE800,0xBC00                                          # What is kept ; written ; read by LDIX etc.
CASES = 36                                                                          # For each instruction
EACH = 10                                                                           # Bytes kept

#
#       The model : m is the registers and memory, n the operand.
#
class Model(object):
    pass

def parity(v): return FP if bin(v).count("1") % 2 == 0 else 0
def shift(f):
    def go(m,n): m.de = f(m.de,(m.bc >> 8) & 31) & 0xFFFF
    return go
def bsra(v,s): return (v - 0x10000 if v & 0x8000 else v) >> s
def bsrf(v,s): return (v - 0x10000) >> s if s else v
def brlc(v,s): return ((v << (s & 15)) | (v >> (16 - (s & 15)))) if s & 15 else v
def swapnib(m,n): m.a = ((m.a << 4) | (m.a >> 4)) & 0xFF
def mirror(m,n): m.a = int("{:08b}".format(m.a)[::-1],2)
def test(m,n):
    v = m.a & n
    m.f = (v & (FS | FX | FY)) | (0 if v else FZ) | FH | parity(v)
def mul(m,n): m.de = (m.de >> 8) * (m.de & 0xFF)
def adda(r):
    def go(m,n):
        setattr(m,r,(getattr(m,r) + m.a) & 0xFFFF)
        m.f &= ~FC
    return go
def addn(r):
    def go(m,n): setattr(m,r,(getattr(m,r) + n) & 0xFFFF)
    return go
def push(m,n): m.top = ((n >> 8) | (n << 8)) & 0xFFFF
def pixeldn(m,n):                                                                   # Bits as Y7 Y6 Y5 Y4 Y3 Y2 Y1 Y0
    y = ((m.hl >> 5) & 0xC0) | ((m.hl >> 2) & 0x38) | ((m.hl >> 8) & 7)
    y = (y + 1) & 0xFF
    m.hl = (m.hl & 0xE01F) | ((y & 0xC0) << 5) | ((y & 0x38) << 2) | ((y & 7) << 8)
def pixelad(m,n):
    d,e = m.de >> 8,m.de & 0xFF
    m.hl = 0x4000 | ((d >> 6) << 11) | ((d & 7) << 8) | (((d >> 3) & 7) << 5) | (e >> 3)
def setae(m,n): m.a = 0x80 >> (m.de & 7)
def block(step,repeat,pattern = False):
    def go(m,n):
        while True:
            v = m.memory[(m.hl & 0xFFF8) | (m.de & 7) if pattern else m.hl]
            if v != m.a: m.memory[m.de] = v
            m.hl,m.de,m.bc = (m.hl + step) & 0xFFFF,(m.de + 1) & 0xFFFF,(m.bc - 1) & 0xFFFF
            if not repeat or m.bc == 0: break
        s = v + m.a
        m.f = (m.f & (FS | FZ | FC)) | (FP if m.bc else 0) | (s & FX) | (FY if s & 2 else 0)
    return go
def ldws(m,n):
    m.memory[m.de] = m.memory[m.hl]
    m.hl = (m.hl & 0xFF00) | ((m.hl + 1) & 0xFF)
    m.de = (m.de + 0x100) & 0xFFFF
    d = m.de >> 8
    m.f = (d & (FS | FX | FY)) | (0 if d else FZ | FC) | (0 if d & 15 else FH) | (FP if d == 0x80 else 0)

#
#       The code after ED, the size of the operand, the model, and flags not compared (what LDPIRX
#       does to bits 3 and 5 isn't worked out).
#
TESTS = [ ("SWAPNIB",0x23,0,swapnib,0),("MIRROR A",0x24,0,mirror,0),("TEST n",0x27,1,test,0),
          ("BSLA DE,B",0x28,0,shift(lambda v,s: v << s),0),("BSRA DE,B",0x29,0,shift(bsra),0),
          ("BSRL DE,B",0x2A,0,shift(lambda v,s: v >> s),0),("BSRF DE,B",0x2B,0,shift(bsrf),0),
          ("BRLC DE,B",0x2C,0,shift(brlc),0),("MUL D,E",0x30,0,mul,0),
          ("ADD HL,A",0x31,0,adda("hl"),0),("ADD DE,A",0x32,0,adda("de"),0),("ADD BC,A",0x33,0,adda("bc"),0),
          ("ADD HL,nn",0x34,2,addn("hl"),0),("ADD DE,nn",0x35,2,addn("de"),0),("ADD BC,nn",0x36,2,addn("bc"),0),
          ("PUSH nn",0x8A,2,push,0),("PIXELDN",0x93,0,pixeldn,0),("PIXELAD",0x94,0,pixelad,0),("SETAE",0x95,0,setae,0),
          ("LDIX",0xA4,0,block(1,False),0),("LDWS",0xA5,0,ldws,0),("LDDX",0xAC,0,block(-1,False),0),
          ("LDIRX",0xB4,0,block(1,True),0),("LDPIRX",0xB7,0,block(0,True,True),FX | FY),("LDDRX",0xBC,0,block(-1,True),0) ]

SOURCECODE = """
            org $8000
            di
            ld sp,$BC00
            ld hl,$E800                     ; What the block instructions write to
            ld de,$E801
            ld bc,$17FF
            ld (hl),0
            ldir
            ld ix,table
            ld iy,$C000
            ld bc,%(count)d
next:       push bc
            ld hl,(ix+0)
            ld (code),hl
            ld hl,(ix+2)
            ld (code+2),hl
            ld l,(ix+4)
            ld h,(ix+5)
            push hl
            pop af
            ld c,(ix+6)
            ld b,(ix+7)
            ld e,(ix+8)
            ld d,(ix+9)
            ld l,(ix+10)
            ld h,(ix+11)
            ld (stack),sp
            ld sp,pushed + 2
code:       db 0,0,0,0
            ld (saved+6),hl
            ld (saved+4),de
            ld (saved+2),bc
            ld sp,saved + 2
            push af
            ld sp,(stack)
            ld hl,saved
            push iy
            pop de
            ld bc,10
            ldir
            push de
            pop iy
            ld hl,0
            ld (pushed),hl
            ld de,12
            add ix,de
            pop bc
            dec bc
            ld a,b
            or c
            jp nz,next
stop:       jr stop
stack:      dw 0
saved:      ds 8
pushed:     dw 0
table:
"""

def main():
    os.makedirs(BUILD,exist_ok = True)
    rnd = random.Random(30205)
    cases,interesting = [],[ 0,1,0x7F,0x80,0xFF,0xFFFF,0x7FFF,0x8000,0x00FF,0xFF00,0x0FFF ]
    source = bytes(rnd.choice([ 0,0x55,rnd.randrange(256) ]) for n in range(1024))
    for name,op,size,model,ignore in TESTS:
        for n in range(CASES):
            word = lambda: rnd.choice(interesting) if n < 8 else rnd.randrange(65536)
            af,bc,de,hl,v = word(),word(),word(),word(),word() & (0xFF if size == 1 else 0xFFFF)
            if op in (0xA4,0xAC,0xB4,0xBC,0xB7,0xA5):                               # These write
                hl,bc = SOURCE + 32 + rnd.randrange(900),rnd.randrange(1,20)
                de = AREA + 32 + rnd.randrange(0x1600)
                af = (rnd.choice([ 0,0x55 ]) << 8) | (af & 0xFF)
                if op == 0xA5 and n == 0: de = 0xFF80                               # D goes to 0
            cases.append((name,op,size,v,model,ignore,af,bc,de,hl))
    table = b""
    for name,op,size,v,model,ignore,af,bc,de,hl in cases:
        code = bytes([ 0xED,op ]) + v.to_bytes(2,"little")[:size]
        table += code.ljust(4,b"\0") + b"".join(r.to_bytes(2,"little") for r in (af,bc,de,hl))
    text = SOURCECODE % { "count":len(cases) }
    for hlix in (0,2):                                                              # (z80asm has no LD HL,(IX+d))
        text = text.replace("ld hl,(ix+%d)\n" % hlix,"ld l,(ix+%d)\n            ld h,(ix+%d)\n" % (hlix,hlix + 1))
    with open(os.path.join(BUILD,"z80n.asm"),"w") as h: h.write(text)
    program = os.path.join(BUILD,"z80n.bin")
    subprocess.run([ "z80asm","-o",program,os.path.join(BUILD,"z80n.asm") ],check = True)
    with open(program,"rb") as h: data = h.read() + table
    assert len(data) < SOURCE - 0x8000 - 64,"Too many cases"
    data = data.ljust(SOURCE - 0x8000,b"\0") + source
    with open(program,"wb") as h: h.write(data)

    m = Model()                                                                     # What it should do
    m.memory = bytearray(65536)
    m.memory[0x8000:0x8000+len(data)] = data
    expected = []
    for name,op,size,v,model,ignore,af,bc,de,hl in cases:
        m.a,m.f,m.bc,m.de,m.hl,m.top = af >> 8,af & 0xFF,bc,de,hl,0
        model(m,v)
        expected.append((m.f,m.a,m.bc,m.de,m.hl,m.top))
    failed = 0
    runs = [ ("This emulator",mamecompare.runNext) ] + ([] if "nomame" in sys.argv else [ ("MAME",mamecompare.runMame) ])
    for who,run in runs:
        memory = run(program,50,BUILD)[0]
        wrong = {}
        for n,(case,e) in enumerate(zip(cases,expected)):
            r = memory[n*EACH:n*EACH+EACH]
            got = (r[0],r[1]) + tuple(r[i] | (r[i+1] << 8) for i in (2,4,6,8))
            if (got[0] ^ e[0]) & ~case[5] or got[1:] != e[1:]: wrong.setdefault(case[0],[]).append((case,e,got))
        area = memory[AREA - 0xC000:] == bytes(m.memory[AREA:])
        print("%s : %d cases of %d instructions, %d wrong. Memory written %s" %
              (who,len(cases),len(TESTS),sum(len(w) for w in wrong.values()),"right" if area else "WRONG"))
        for name in wrong:
            case,e,got = wrong[name][0]
            show = lambda t: "F %02X A %02X BC %04X DE %04X HL %04X (SP) %04X" % t
            print("  %-10s %3d wrong. AF %04X BC %04X DE %04X HL %04X n %04X\n     should be %s\n     is        %s" %
                  ((name,len(wrong[name])) + case[6:] + (case[3],show(e),show(got))))
        if who != "MAME": failed += len(wrong) + (not area)
    return 1 if failed else 0

sys.exit(main())
