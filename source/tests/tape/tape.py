#!/usr/bin/env python3
#
#       Tapes : a BASIC program that draws nothing but the border's colour is loaded by a 48K ROM's own LOAD, from a .tap
#       and from .tzx files that say the same thing in each kind of block.
#
#       python3 source/tests/tape/tape.py <a 48K ROM, such as Debian's /usr/share/spectrum-roms/opense.rom> [keywords]
#
import concurrent.futures,os,shutil,struct,subprocess,sys,tempfile

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__),"../../.."))

def Block(flag,data):                                                               # With its flag and check byte
    body = bytes([flag]) + data
    check = 0
    for b in body: check ^= b
    return body + bytes([check])

def Number(n): return str(n).encode() + bytes([14,0,0,n & 255,n >> 8,0])
def Line(n,data): return struct.pack(">H",n) + struct.pack("<H",len(data) + 1) + data + b"\r"

#       10 BORDER 2 : POKE 50000,123 : POKE 50001,45 : PAUSE 0      (and some length, so it takes a while)
PROGRAM = Line(10,b"\xE7" + Number(2) + b":\xF4" + Number(50000) + b"," + Number(123) + b":\xF4" + Number(50001) + b"," + Number(45)) \
        + Line(20,b"\xEA" + b"tape " * 100) + Line(30,b"\xF2" + Number(0))
HEADER = Block(0,b"\0" + b"test      " + struct.pack("<HHH",len(PROGRAM),10,len(PROGRAM)))
DATA = Block(255,PROGRAM)
BLOCKS = (HEADER,DATA)

def Bits(block): return [(b >> (7 - i)) & 1 for b in block for i in range(8)]
def Leader(block): return 8063 if block[0] < 128 else 3223
def Three(n): return struct.pack("<I",n)[:3]
def Waves(block):                                                                   # Every half wave
    return [2168] * Leader(block) + [667,735] + [n for b in Bits(block) for n in [1710 if b else 855] * 2] + [945]
def Tzx(*blocks): return b"ZXTape!\x1A\x01\x14" + b"".join(blocks)
def Turbo(block,zero,one): return b"\x11" + struct.pack("<HHHHHHBH",2168,667,735,zero,one,Leader(block),8,1000) + Three(len(block)) + block
def Pulses(waves): return b"".join(b"\x13" + bytes([len(waves[i:i + 255])]) + struct.pack("<%dH" % len(waves[i:i + 255]),*waves[i:i + 255]) for i in range(0,len(waves),255))
def Samples(block):                                                                 # At 79 cycles each
    bits,level,at,done = [],0,0,0
    for w in Waves(block):
        level ^= 1;at += w
        while done * 79 < at: bits.append(level);done += 1
    while len(bits) % 8: bits.append(level)
    data = bytes(int("".join(map(str,bits[i:i + 8])),2) for i in range(0,len(bits),8))
    return b"\x15" + struct.pack("<HHB",79,1000,8) + Three(len(data)) + data
def Runs(block):                                                                    # 44100 a second
    data,at,done = b"",0,0
    for w in Waves(block):
        at += w;n = round(at * 44100 / 3500000) - done;done += n
        data += bytes([n]) if 0 < n < 256 else b"\0" + struct.pack("<I",n)
    return b"\x18" + struct.pack("<IH",len(data) + 10,1000) + Three(44100) + b"\x01" + struct.pack("<I",len(Waves(block))) + data
def General(block):                                                                 # Its own symbols for the leader and the bits
    data = struct.pack("<HIBBIBB",1000,2,2,2,len(block) * 8,2,2)
    data += b"\0" + struct.pack("<HH",2168,0) + b"\0" + struct.pack("<HH",667,735) + b"\0" + struct.pack("<H",Leader(block)) + b"\1" + struct.pack("<H",1)
    data += b"\0" + struct.pack("<HH",855,855) + b"\0" + struct.pack("<HH",1710,1710) + block
    return b"\x19" + struct.pack("<I",len(data)) + data
def Pieces(block): return b"\x12" + struct.pack("<HH",2168,Leader(block)) + b"\x13\x02" + struct.pack("<HH",667,735) + b"\x14" + struct.pack("<HHBH",855,1710,8,1000) + Three(len(block)) + block

TAPES = {
    "a .tap" : ("t.tap",b"".join(struct.pack("<H",len(b)) + b for b in BLOCKS)),
    "$10, the Spectrum's own" : ("t.tzx",Tzx(*[b"\x10" + struct.pack("<HH",1000,len(b)) + b for b in BLOCKS])),
    "$11, data at any speed" : ("t.tzx",Tzx(*[Turbo(b,780,1560) for b in BLOCKS])),
    "$12, $13 and $14, in pieces" : ("t.tzx",Tzx(*[Pieces(b) for b in BLOCKS])),
    "$13, only lengths" : ("t.tzx",Tzx(*[Pulses(Waves(b)) + b"\x20" + struct.pack("<H",1000) for b in BLOCKS])),
    "$15, samples" : ("t.tzx",Tzx(*[Samples(b) for b in BLOCKS])),
    "$18, runs of samples" : ("t.tzx",Tzx(*[Runs(b) for b in BLOCKS])),
    "$19, generalized" : ("t.tzx",Tzx(*[General(b) for b in BLOCKS])),
    "text, a group, a loop and a stop" : ("t.tzx",Tzx(b"\x30\x05hello",b"\x21\x01g",b"\x24\x02\x00\x20\x10\x00\x25",Turbo(HEADER,855,1710),b"\x20\x00\x00",b"\x22",Turbo(DATA,855,1710)))
}

def Try(item):
    what,(name,data) = item
    with tempfile.TemporaryDirectory() as d:
        shutil.copy(sys.argv[1],d + "/48.rom")
        with open(d + "/" + name,"wb") as f: f.write(data)
        command = [ROOT + "/build/next","-storage",d,"-headless","-speed","0","-rom","/48.rom","-tape","/" + name,"-type",'j""\\n' if KEYWORDS else 'LOAD ""\\n',"-frames","2600","-dump",d + "/m"]
        subprocess.run(command,env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"),capture_output = True,timeout = 100)
        try: memory = open(d + "/m","rb").read()
        except FileNotFoundError: memory = b""
    return what,memory[50000 - 0xC000:50002 - 0xC000] == bytes([123,45])

if len(sys.argv) < 2: sys.exit("tape.py <48K ROM> [keywords]")
KEYWORDS = "keywords" in sys.argv[2:]                                               # As Sinclair's ROM : J is LOAD
failed = 0
with concurrent.futures.ThreadPoolExecutor(4) as pool:
    for what,ok in pool.map(Try,TAPES.items()):
        print(("ok      " if ok else "FAILED  ") + what);failed += not ok
sys.exit(1 if failed else 0)
