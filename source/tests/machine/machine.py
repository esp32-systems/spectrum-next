# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   Run a machine test here and in MAME, and compare both with what it should be
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 machine.py [nomame] <test.asm> ...
#
#       Needs z80asm. Each "keep" in the test is a result, and may have ";= name : value".
#

import sys,os,re,subprocess
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import mamecompare

BUILD = os.path.join(HERE,"build")
FRAMES = 60

#
#       The names of the results, in order : a test of registers has two for each, by its table.
#
def results(source):
    code,_,data = source.partition("\nregisters:")
    table = [ int(v,16) for v in re.findall(r"\$([0-9A-F]{2})",data) ]
    out = []
    for line in code.split("\n"):
        m = re.match(r"\S*\s+keep\s*(;=\s*(.*) : ([0-9A-F]{2}))?$",line.rstrip())
        if m and m.group(1): out.append((m.group(2),int(m.group(3),16)))
        elif m and table:
            out += [ ("NextREG $%02X : %s" % (r,v),None) for r in table for v in ("$55","$AA") ]
            table = []
        elif m and not (out and out[-1][0].endswith("$AA")): out.append(("(not checked)",None)) # (That is the loop's second)
    return out

#
#       z80asm doesn't have the Z80N's instructions.
#
def translate(source):
    lines = []
    for line in source.split("\n"):
        line = re.sub(r"\bnextreg ([^,;]+),a\b",r"db $ED,$92,\1",line)
        line = re.sub(r"\bnextreg ([^,;]+),([^;]+)",r"db $ED,$91,\1,\2",line)
        m = re.match(r"(\S*\s+)keep\b",line)
        if m: lines += [ m.group(1) + "ld (ix+0),a","            inc ix" ]
        else: lines.append(line)
    return "\n".join(lines)

def run(name,mame):
    with open(name) as h: source = h.read()
    base = os.path.join(BUILD,os.path.splitext(os.path.basename(name))[0])
    with open(base + ".asm","w") as h: h.write(translate(source))
    subprocess.run([ "z80asm","-o",base + ".test",base + ".asm" ],check = True,timeout = 10)
    here = mamecompare.runNext(base + ".test",FRAMES,BUILD)[0]
    there = mamecompare.runMame(base + ".test",FRAMES,BUILD)[0] if mame else None
    bad = 0
    names = results(source)
    for i,(what,value) in enumerate(names):
        wrong = value is not None and here[i] != value
        bad += wrong
        if wrong or (mame and here[i] != there[i]):
            print("  %-46s %02X%s%s%s" % (what,here[i],", MAME %02X" % there[i] if mame else "",
                  ", should be %02X" % value if value is not None else "","   WRONG" if wrong else ""))
    print("%s : %d results, %d wrong" % (os.path.basename(name),len(names),bad))
    return bad

def main(args):
    os.makedirs(BUILD,exist_ok = True)
    mame = "nomame" not in args
    tests = [ a for a in args if a != "nomame" ]
    with ThreadPoolExecutor(4) as pool: return 1 if sum(pool.map(lambda t:run(t,mame),tests)) else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
