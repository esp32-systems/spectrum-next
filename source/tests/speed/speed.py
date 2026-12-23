# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      speed.py
#       Purpose :   How fast the Z80N runs, flat out, on different kinds of work
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 speed.py [port] [name ...]
#
#       Each is a loop at $8000, with interrupts off and just the ULA shown. The figure is how many times
#       faster than a real Next it goes, at each of the Z80's speeds : less than 1 is too slow. (It needs
#       z80asm.)
#

import os,subprocess,sys,time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import control

LOOPS = {
    "registers":  "l: ld a,b\n add a,c\n ld e,a\n xor d\n ld b,a\n inc c\n and e\n ld d,a\n or c\n djnz l\n jr l",
    "flags":      "l: cp 10\n jr c,m\n sub 10\nm: adc a,3\n rra\n jr nc,n\n inc a\nn: jp l",
    "words":      "l: inc hl\n add hl,de\n dec bc\n ld a,b\n or c\n ex de,hl\n sbc hl,bc\n jr l",
    "memory":     "l: ld hl,$9000\n ld b,0\nm: ld a,(hl)\n add a,3\n ld (hl),a\n inc hl\n djnz m\n jr l",
    "index":      "l: ld ix,$9000\nm: ld a,(ix+1)\n ld (ix+5),a\n add a,(ix+2)\n inc ix\n jr nz,m\n jr l",
    "ldir":       "l: ld hl,$9000\n ld de,$A000\n ld bc,$1000\n ldir\n jr l",
    "calls":      "l: call sub\n call sub\n jr l\nsub: push bc\n push hl\n pop hl\n pop bc\n ret",
    "ports":      "l: ld bc,$243B\n ld a,$1F\n out (c),a\n inc b\nm: in a,(c)\n cp 200\n jr m",
    "nextregs":   "l: inc a\n db $ED,$92,$32\n db $ED,$91,$7F,$12\n jr l",
    "large":      None,                                                             # 16K of code, that all runs in turn
}

def assemble(text):
    p = subprocess.run([ "z80asm","-o","-","-" ],input = ("  org $8000\n di\n ld sp,$FF00\n" + text + "\n").encode(),
                       capture_output = True)
    if p.returncode != 0: raise SystemExit(p.stderr.decode())
    return p.stdout

def main(args):
    port = args.pop(0) if args and (args[0].startswith("tcp:") or "/" in args[0]) else control.DEFAULT_PORT
    link = control.Link(port)
    link.Command("RESET","1");link.Command("PAUSE")
    for reg,value in ((0x03,0xB3),(0x50,0),(0x51,1),(0x52,2),(0x54,4),(0x55,5),(0x56,6),(0x57,7),(0x15,0),(0x6B,0)):
        link.Command("NEXTREG","%X" % reg,"%X" % value)
    print("%-10s" % "" + "".join("%9s" % s for s in ("3.5MHz","7MHz","14MHz","28MHz")))
    worst = 99
    for name,text in LOOPS.items():
        if args and name not in args: continue
        code = assemble(text or "l:" + " ld a,(hl)\n inc hl\n xor e\n ld e,a\n add a,c\n ld c,a\n bit 3,h\n inc de\n" * 1800 + " jp l")
        control.WriteMemory(link,0x8000,code)
        results = []
        for speed in range(4):
            link.Command("NEXTREG","7","%X" % speed);link.Command("SETREG","PC","8000")
            link.Command("RESUME");link.Command("SPEED","0")
            time.sleep(0.15);a = control.Stats(link);time.sleep(0.6);b = control.Stats(link)
            results.append((b[1] - a[1]) / ((3500000 << speed) * (b[0] - a[0]) / 1e6))
            link.Command("PAUSE")
        print("%-10s" % name + "".join("%9.2f" % r for r in results))
        worst = min(worst,results[3])
    link.Command("SPEED","1");link.Command("RESET","1");link.Command("RESUME")
    print("The slowest, at 28MHz : %.2f times real speed" % worst)

if __name__ == "__main__": main(sys.argv[1:])
