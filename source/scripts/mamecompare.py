# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      mamecompare.py
#       Purpose :   Run a test program in this emulator and in MAME, and compare them.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 mamecompare.py [-frames n] [-out directory] <program> ...
#
#       Each program is run for a number of frames, from $8000, with the interrupts off, then memory
#       from $C000 up is compared. What each made, with a picture, is left in the
#       directory (build) : <program>.next.mem, .mame.mem, .next.ppm, .mame.png.
#
#       MAME needs a boot ROM. The FPGA source's bootrom.bin has to be boot-30204.bin, and
#       bootrom_ab.bin boot-30204-ab.bin, in the directory specnext_ks3 in $MAMEROMS (or ~/mame/roms).
#
#       As a module : runNext(), runMame().
#

import sys,os,subprocess

HERE = os.path.dirname(os.path.abspath(__file__))
NEXT = os.path.join(HERE,"..","..","build","next")
ROMS = os.environ.get("MAMEROMS",os.path.expanduser("~/mame/roms"))
MACHINE = "specnext_ks3"
START = 5                                                                           # The frame MAME starts it at

LUA = """
local n = 0
emu.register_frame_done(function()
    n = n + 1
    local cpu = manager.machine.devices[":maincpu"]
    local space = cpu.spaces["program"]
    if n == %(start)d then
        local f = io.open("%(program)s","rb")
        local data = f:read("*a")
        f:close()
        for i = 1,#data do space:write_u8(0x7FFF + i,data:byte(i)) end
        cpu.state["IFF1"].value = 0
        cpu.state["IFF2"].value = 0
        cpu.state["PC"].value = 0x8000
    end
    if n == %(end)d then
        local f = io.open("%(memory)s","wb")
        for a = 0xC000,0xFFFF do f:write(string.char(space:read_u8(a))) end
        f:close()
        manager.machine.video:snapshot()
        manager.machine:exit()
    end
end)
"""

def runNext(program,frames,out):
    """Run it here. Its memory from $C000, and the name of the picture."""
    base = os.path.join(out,os.path.splitext(os.path.basename(program))[0] + ".next")
    subprocess.run([ NEXT,"-headless","-speed","0","-frames",str(frames),"-test",program,
                     "-dump",base + ".mem","-screenshot",base + ".ppm" ],check = True,stdout = subprocess.DEVNULL,
                     stderr = subprocess.DEVNULL,timeout = 60)
    with open(base + ".mem","rb") as h: return h.read(),base + ".ppm"

def runMame(program,frames,out):
    """The same in MAME."""
    out = os.path.abspath(out)
    base = os.path.join(out,os.path.splitext(os.path.basename(program))[0] + ".mame")
    with open(base + ".lua","w") as h:
        h.write(LUA % { "program":os.path.abspath(program),"start":START,"end":START + frames,"memory":base + ".mem" })
    for name in (base + ".mem",base + ".png"):
        if os.path.exists(name): os.remove(name)
    subprocess.run([ "mame",MACHINE,"-rompath",ROMS,"-noplugins","-video","none","-sound","none","-nothrottle",
                     "-skip_gameinfo","-autoboot_script",base + ".lua","-snapshot_directory",out,"-snapname",
                     os.path.basename(base),"-cfg_directory",out,"-nvram_directory",out,"-homepath",out ],
                     stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL,timeout = 120)
    if not os.path.exists(base + ".mem"): raise SystemExit("MAME didn't run %s (is its boot ROM in %s ?)" % (program,ROMS))
    with open(base + ".mem","rb") as h: return h.read(),base + ".png"

def difference(a,b):
    """The first few places two memories differ, as text."""
    places = [ n for n in range(len(a)) if a[n] != b[n] ]
    return "%d differ : %s" % (len(places)," ".join("%04X %02X/%02X" % (0xC000 + n,a[n],b[n]) for n in places[:8]))

def main(args):
    frames,out = 50,"build"
    while args and args[0].startswith("-"):
        if args[0] == "-frames": frames = int(args[1])
        elif args[0] == "-out": out = args[1]
        else: raise SystemExit("What is %s ?" % args[0])
        args = args[2:]
    if not args: raise SystemExit("python3 mamecompare.py [-frames n] [-out directory] <program> ...")
    os.makedirs(out,exist_ok = True)
    bad = 0
    for program in args:
        here,there = runNext(program,frames,out)[0],runMame(program,frames,out)[0]
        print("%-24s %s" % (os.path.basename(program),"the same" if here == there else difference(here,there)))
        bad += here != there
    return 1 if bad else 0

if __name__ == "__main__": sys.exit(main(sys.argv[1:]))
