#!/usr/bin/env python3
# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      machine.py
#       Purpose :   What belongs to the Spectrum Next in control.py.
#       Date :      27th December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       control.py is the same in every emulator. The settings, and what they do, are at its start.
#
# *******************************************************************************************
# *******************************************************************************************

from control import *

NAME = "the Spectrum Next"
GREETING = "SPECNEXTCONTROL"
ROMS = "spectrum-next"
HAS = "tape start try sound network profile regs load type menu"
FRAME_RATE = 28000000 / (312 * 448 * 4)   # 50.08 frames a second, as a 48K
REGISTERS = ["AF","BC","DE","HL","IX","IY","SP","PC","AF'","BC'","DE'","HL'","I","R","IM","IFF"]
FLAGS = ("AF","SZ5H3PNC")
START_WORD = "LOAD"
START_DIRECTORY = "/software/spectrum-next"
BARE_NONE = True
LOAD_AT = 0
TYPING = (5,0)
MEMORIES = { "page":("PAGE {0}",None,"one of the 8K pages") }

ALIASES.update({ "page":"peek page" }) # Old words for them

@Command("image <local> [file]","copy a card image, but not its empty parts (default /systems/roms/spectrum-next/next.img)","files",words = (1,2))
def ImageCommand(link,storage,words,args):
    name = words[1] if len(words) > 1 else "/systems/roms/spectrum-next/next.img"
    storage.WriteImage(name,words[0])

@Command("reset [cold]","reset, as the reset key, or as turning it off and on",words = (0,1))
def ResetCommand(link,storage,words,args):
    link.Command("RESET","1" if words else "0")

@Command("in <port>","read a port (16 bits)","memory",words = (1,1))
def InCommand(link,storage,words,args):
    print(link.Command("IN","{0:X}".format(Number(words[0]))))

@Command("out <port> <byte>","write a port","memory",words = (2,2))
def OutCommand(link,storage,words,args):
    link.Command("OUT","{0:X}".format(Number(words[0])),"{0:X}".format(Number(words[1])))

@Command("nextreg [reg [byte]]","show all the NextREGs, or one, or write one","memory",words = (0,2))
def NextregCommand(link,storage,words,args):
    if words:
        print(link.Command("NEXTREG",*["{0:X}".format(Number(w)) for w in words]))
    else:
        Dump(0,bytes(int(link.Command("NEXTREG","{0:X}".format(r)),16) for r in range(256)))

@Command("slots","the page in each 8K of the Z80's memory","memory")
def SlotsCommand(link,storage,words,args):
    for slot in range(8):
        page = link.Command("NEXTREG","{0:X}".format(0x50 + slot))
        print("{0:04X}  {1}".format(slot * 0x2000,"ROM" if page == "FF" else page))

@Command("nmi [drive]","press the NMI button, or the Drive one","input",words = (0,1))
def NmiCommand(link,storage,words,args):
    link.Command("NMI","1" if words else "0")
