# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      worst.py
#       Purpose :   Time drawing on the board, with more and more layers
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 worst.py [port]
#
#       Every line changes in each frame (the program scrolls), so each is drawn and put on the display.
#       The time is core 1's, for a frame, with the Z80 at 28MHz and real speed.
#

import sys,os,time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import control,layers

CASES = [ ("ULA",0,0,0,0),("ULA, tilemap 40",0x80,0,0,0),("ULA, tilemap 80",0xC0,0,0,0),("Layer 2, 256",0,1,0,0),
          ("Layer 2, 320",0,1,0x10,0),("Layer 2, 640",0,1,0x20,0),("ULA, 128 sprites",0,0,0,1),
          ("Layer 2 320, tilemap 40, sprites",0x80,1,0x10,1),("Everything, Layer 2 and tilemap 640",0xC0,1,0x20,1) ]


def main(args):
    link = control.Link(args[0] if args else control.DEFAULT_PORT)
    scene = layers.Scene(2)
    scene.nr.update({ 0x43:0,0x68:0,0x26:0,0x27:0,0x16:0,0x17:0,0x30:0,0x2F:0,0x31:0,0x14:0xE3,0x4A:0 })
    scene.ulaPlus = scene.shadow = False;scene.ff = 0
    scene.clips = [ [ 0,255,0,255 ],[ 0,255,0,255 ],[ 0,255,0,191 ],[ 0,159,0,255 ] ]
    for i,s in enumerate(scene.sprites): s[:] = [ (i * 20) & 255,(i // 13) * 24,0,0x80 | (i & 63),0 ]
    link.Command("RESET","1");link.Command("PAUSE")                                 # (Not in the middle of its firmware)
    link.Command("NEXTREG","3","B3");link.Command("NEXTREG","7","3");link.Command("NEXTREG","22","4")
    #   loop : inc a ; nextreg $16,$17,$30,$31,$26 ; wait for line 0
    code = "F3 3C ED9216 ED9230 ED9226 ED9217 ED9231 57 013B24 3E1F ED79 04 ED78 FEC8 20FA ED78 FEC8 28FA 7A 18DF"
    scene.nr[0x15] = 0
    scene.send(link)
    code = bytes.fromhex(code.replace(" ",""))
    code = code[:-1] + bytes([ (1 - len(code)) & 0xFF ])                            # Back to the INC A
    control.WriteMemory(link,0x8000,code)
    link.Command("SETREG","PC","8000")
    for name,tiles,two,resolution,sprites in CASES:
        def reg(n,v): link.Command("NEXTREG","%X" % n,"%X" % v)
        reg(0x6B,tiles);reg(0x70,resolution);reg(0x15,0x02 | sprites);link.Command("OUT","123B","2" if two else "0")
        link.Command("RESUME");link.Command("SPEED","1")
        time.sleep(0.5)
        a = control.Stats(link);control.Tasks(link)
        time.sleep(2)
        b = control.Stats(link);tasks = control.Tasks(link)
        us,busy,frames,drawn = b[0] - a[0],b[2] - a[2],b[3] - a[3],b[4] - a[4]
        video = tasks.get("video",(1,0))[1]
        print("%-38s %5.1f frames a second, %5.1f drawn ; %5.1fms each, %3d%% of core 1 ; core 0 %3d%%" %
              (name,frames * 1e6 / us,drawn * 1e6 / us,video / 1000 / max(1,drawn),video * 100 / us,busy * 100 / us))
    link.Close()

if __name__ == "__main__": main(sys.argv[1:])
