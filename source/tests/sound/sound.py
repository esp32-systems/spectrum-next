# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      sound.py
#       Purpose :   Check what is heard : frequencies, levels, stereo, the envelope and the DACs
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       Each test is a small Z80 program, run without a window, with the sound saved. What it should be
#       is worked out from the FPGA source : the chips count at 1.75MHz / 16 for a whole wave.
#

import os,sys,struct,subprocess,math
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
NEXT = os.path.join(HERE,"..","..","..","build","next")
BUILD = os.path.join(HERE,"build")
FRAMES = 110                                                                        # A bit over 2 seconds

def reg(n,v): return bytes([ 0xED,0x91,n,v ])
def out(port,v): return bytes([ 0x01,port & 255,port >> 8,0x3E,v,0xED,0x79 ])
def ay(r,v): return out(0xFFFD,r) + out(0xBFFD,v)
START = b"\xF3" + reg(0x08,0x1A) + reg(0x06,0) + reg(0x09,0)
STOP = b"\x18\xFE"

def listen(name,code):
    """Run it, and get the left and right samples of the last 2 seconds."""
    os.makedirs(BUILD,exist_ok = True)
    base = os.path.join(BUILD,name)
    with open(base + ".bin","wb") as h: h.write(START + code)
    subprocess.run([ NEXT,"-headless","-speed","0","-frames",str(FRAMES),"-test",base + ".bin","-sound",base + ".wav" ],
                   stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL,timeout = 50)
    d = open(base + ".wav","rb").read()
    rate = struct.unpack("<I",d[24:28])[0]
    s = struct.unpack("<%dh" % ((len(d) - 44) // 2),d[44:])
    return rate,s[0::2][-2 * rate:],s[1::2][-2 * rate:]

def frequency(rate,s):
    """By when it goes up through the middle, first and last."""
    middle = (max(s) + min(s)) / 2
    ups = [ i + (middle - s[i]) / (s[i + 1] - s[i]) for i in range(len(s) - 1) if s[i] < middle <= s[i + 1] ]
    return 0 if len(ups) < 2 else (len(ups) - 1) * rate / (ups[-1] - ups[0])

def size(s): return (max(s) - min(s)) / 5                                           # In the mixer's units

wrong = [ 0,0 ]
def check(what,is_,wanted,within):
    ok = abs(is_ - wanted) <= within
    wrong[0] += 1
    if not ok: wrong[1] += 1
    print("  %-44s %10.2f, should be %10.2f%s" % (what,is_,wanted,"" if ok else "   WRONG"))

def tone(p,chip = 0,channel = 0,volume = 15):
    return ay(channel * 2,p & 255) + ay(channel * 2 + 1,p >> 8) + ay(8 + channel,volume) + ay(7,0xFF & ~(1 << channel))

def wave(ticks):                                                                    # A square wave on $FE, by a loop
    n = (ticks - 4 - 7 - 11 - 7 - 12 + 5) // 13                                     # xor n ; out ; ld b ; djnz ; jr
    code = b"\x3E\x00" + b"\xEE\x10\xD3\xFE\x06" + bytes([ n ]) + b"\x10\xFE\x18" + bytes([ 256 - 10 ])
    return code,3500000 / 2 / (7 + 11 + 7 + 13 * n - 5 + 12)

def main():
    beep,beepAt = wave(2000)
    cases = {
        "tone1000":tone(109),"tone100":tone(1094),"toneB":tone(500,0,1),"toneC":tone(500,0,2),
        "ym":tone(1000,0,0,9),"aymode":reg(0x06,1) + tone(1000,0,0,9),
        "acb":reg(0x08,0x3A) + tone(500,0,2),"mono":reg(0x09,0x20) + tone(500),
        "chip2":out(0xFFFD,0xFE) + tone(300),"chip3left":out(0xFFFD,0xDD) + tone(300),
        "saw":ay(11,20) + ay(12,0) + ay(8,16) + ay(13,8),"triangle":ay(11,20) + ay(12,0) + ay(8,16) + ay(13,14),
        "beeper":beep,"dac":b"\x3E\x00\xD3\x0F\x06\x80\x10\xFE\xEE\xFF\x18\xF6",
        "mirror":b"\x3E\x00\xED\x92\x2D\x06\x80\x10\xFE\xEE\xFF\x18\xF5",
    }
    with ThreadPoolExecutor(8) as pool: got = dict(zip(cases,pool.map(lambda n:listen(n,cases[n] + STOP),cases)))
    def f(name,side = 1): return frequency(got[name][0],got[name][side])
    def clock(p): return 1750000 / 16 / p
    for name,p in (("tone1000",109),("tone100",1094)): check("A tone of period %d" % p,f(name),clock(p),clock(p) / 1000)
    check("on both sides (B)",f("toneB",2),clock(500),clock(500) / 1000)
    check("Its size, for volume 15",size(got["mono"][1]),255,14)
    check("A isn't on the right",size(got["tone1000"][2]),0,0)
    check("B is as loud on the left",size(got["toneB"][1]),255,14)
    check("and right",size(got["toneB"][2]),255,14)
    check("C isn't on the left",size(got["toneC"][1]),0,0)
    check("but is in ACB",size(got["acb"][1]),255,14)
    check("A is on the right in mono",size(got["mono"][2]),255,14)
    check("Volume 9 of a YM",size(got["ym"][1]),0x25,4)
    check("and of an AY",size(got["aymode"][1]),0x41,4)
    check("The second chip",f("chip2"),clock(300),clock(300) / 1000)
    check("The third, only on the left",size(got["chip3left"][2]),0,0)
    check("and it is there",f("chip3left"),clock(300),clock(300) / 1000)
    check("An envelope of 32 steps, falling",f("saw"),1750000 / 8 / 20 / 32,0.4)
    check("Up and down, with the ends twice",f("triangle"),1750000 / 8 / 20 / 64,0.4)
    check("The beeper",f("beeper"),beepAt,beepAt / 1000)
    check("Its size",size(got["beeper"][1]),512,30)
    loop = 3500000 / 2
    check("A DAC, by port $0F",f("dac"),loop / (11 + 7 + 127 * 13 + 8 + 7 + 12),1.1)
    check("Its size",size(got["dac"][1]),1020,40)
    check("B isn't on the right",size(got["dac"][2]),0,0)
    check("By NextREG $2D, both sides",size(got["mirror"][2]),1020,40)
    print("Sound : %d results, %d wrong" % tuple(wrong))
    return 1 if wrong[1] else 0

if __name__ == "__main__": sys.exit(main())
