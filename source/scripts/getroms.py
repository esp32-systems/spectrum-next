# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      getroms.py
#       Purpose :   Gets the Next's boot ROM from its own project, if it is the right one.
#       Date :      25th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 getroms.py [directory]
#
#       The directory is build/roms/spectrum-next if not given, where the PC's emulator looks as well as in
#       /systems/roms/spectrum-next on its storage. "control.py roms" sends them from there to the SD card. Nothing is
#       written unless all are right. See documents/roms.md.
#
import hashlib,os,sys,urllib.request

TARGET = os.path.join(os.path.dirname(os.path.abspath(__file__)),"../../build/roms/spectrum-next")
SOURCE = "https://gitlab.com/SpectrumNext/ZX_Spectrum_Next_FPGA/-/raw/30205/cores/zxnext/src/rom/"
ROMS = { "bootrom.bin":"33f04fd104eb428eff1afe18854e3fc232019a20948ce8efed01f04f1196d815" }  # SHA-256

def Get():
    files = {}
    for name in ROMS:
        with urllib.request.urlopen(SOURCE + name,timeout = 60) as f: files[name] = f.read()
    return files

def Main(target):
    files = Get()
    for name,sha in ROMS.items():
        if hashlib.sha256(files.get(name,b"")).hexdigest() != sha: sys.exit("{0} isn't the right ROM".format(name))
    os.makedirs(target,exist_ok = True)
    for name in ROMS:
        with open(os.path.join(target,name),"wb") as f: f.write(files[name])
    print("{0} ROMs, in {1}".format(len(ROMS),target))

if __name__ == "__main__": Main(sys.argv[1] if len(sys.argv) > 1 else TARGET)
