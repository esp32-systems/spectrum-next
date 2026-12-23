# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      load.py
#       Purpose :   Test loading .nex, .sna and .snx files, on the PC
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 load.py [file.nex] ...
#
#       Makes a snapshot of each kind, and a .nex, with every bank different, and checks the memory,
#       registers and paging after loading. Then the banks of any .nex files given are checked.
#

import sys,os,time,random,subprocess,shutil

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import control

NEXT = os.path.join(HERE,"..","..","..","build","next")
STORE = os.path.join(HERE,"build","store")
ORDER = [ 5,2,0,1,3,4,6,7 ] + list(range(8,112))                                    # A .nex's banks
bad = 0

def check(what,here,wanted):
    global bad
    if here != wanted:
        bad += 1
        print("  %s is %s, should be %s   WRONG" % (what,here,wanted))

def getBank(link,bank):
    data = b""
    for page in (bank * 2,bank * 2 + 1):
        for offset in (0,0x1000):
            data += bytes.fromhex(link.Command("PAGE","%X" % page,"%X" % offset,"1000"))
    return data

#
#       What was in the file, but for where the program may have pushed something.
#
def checkBank(link,name,bank,wanted):
    here = getBank(link,bank)
    differ = [ i for i in range(0x4000) if here[i] != wanted[i] ]
    check("%s bank %d, bytes different" % (name,bank),len(differ),0)

def load(link,name):
    link.Command("PAUSE")
    link.Command("LOAD",control.Name("/" + name))

def main(files):
    shutil.rmtree(STORE,ignore_errors = True)
    os.makedirs(STORE)
    random.seed(1)
    banks = [ random.randbytes(0x4000) for i in range(112) ]
    def write(name,data):
        with open(os.path.join(STORE,name),"wb") as h: h.write(data)
    regs = bytes([ 0x3F ]) + bytes(range(1,19)) + bytes([ 4,0x85,0x21,0x43 ]) + b"\x00\x90" + bytes([ 1,5 ])
    b2 = bytearray(banks[2]);b2[0x1000:0x1002] = b"\x34\x82";banks[2] = bytes(b2)   # The 48K's PC is on the stack
    write("48.sna",regs + banks[5] + banks[2] + banks[0])
    write("48.snx",regs + banks[5] + banks[2] + banks[0])
    write("128.sna",regs + banks[5] + banks[2] + banks[3] + b"\x34\x82\x13\x00" +
                    b"".join(banks[b] for b in (0,1,4,6,7)))
    header = bytearray(512)
    header[0:8] = b"NextV1.2"
    header[12:16] = b"\x00\x90\x34\x82"
    used = [ 0,2,5,7,20,111 ]
    for b in used: header[18 + b] = 1
    header[139] = 20
    write("made.nex",bytes(header) + b"".join(banks[b] for b in ORDER if b in used))
    for f in files: shutil.copy(f,STORE)
    process = subprocess.Popen([ NEXT,"-headless","-control","-storage",STORE ],stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        time.sleep(1)
        link = control.Link(control.RUNTIME_PORT)
        for name,loaded,slot6,sp in (("48.sna",(5,2,0),"00","9002"),("48.snx",(5,2,0),"00","9002"),
                                     ("128.sna",(5,2,3,0,1,4,6,7),"06","9000")):
            load(link,name)
            r = link.Command("REGS").split()
            check(name + " AF,BC,DE,HL,IX,IY",r[:6],[ "4321","0E0D","0C0B","0A09","1211","100F" ])
            check(name + " SP,PC",r[6:8],[ sp,"8234" ])
            check(name + " AF',BC',DE',HL'",r[8:12],[ "0807","0605","0403","0201" ])
            check(name + " I,R,IM,IFF",r[12:],[ "3F","85","1","1" ])
            check(name + " slot 6",link.Command("NEXTREG","56"),slot6)
            for b in loaded: checkBank(link,name,b,banks[b])
        load(link,"made.nex")
        check("made.nex SP,PC",link.Command("REGS").split()[6:8],[ "9000","8234" ])
        check("made.nex slots 6 and 7",[ link.Command("NEXTREG",r) for r in ("56","57") ],[ "28","29" ])
        for b in used: checkBank(link,"made.nex",b,banks[b])
        for f in files:
            name = os.path.basename(f)
            if not name.lower().endswith(".nex"): continue
            with open(f,"rb") as h: data = h.read()
            load(link,name)
            there = [ b for b in ORDER if data[18 + b] ]
            at = len(data) - len(there) * 0x4000                                    # (Nothing after them, in these)
            for b in there:
                checkBank(link,name,b,data[at:at + 0x4000]);at += 0x4000
            check(name + " SP,PC",link.Command("REGS").split()[6:8],[ "%02X%02X" % (data[i + 1],data[i]) for i in (12,14) ])
            print("  %s : %d banks" % (name,len(there)))
        link.Close()
    finally:
        process.terminate();process.wait()
    print("Loading : %d wrong" % bad)
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
