# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      input.py
#       Purpose :   Test the joysticks, the mouse and the extra keys, with pretended USB devices
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

import os,sys,struct,subprocess,time

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE,"..","..")
sys.path.insert(0,os.path.join(SOURCE,"scripts"))
import control

PORT = 6655
#
#       A pad : X and Y (0-255), and 16 buttons.
#
PAD = bytes.fromhex("05010905A1010901A10009300931150026FF00750895028102C005091901291015002501750195108102C0")
A,B,X,Y,LB,RB,VIEW,MENU = 0x02,0x04,0x01,0x08,0x10,0x20,0x100,0x200                  # As the usual pad numbers them

wrong = [ 0,0 ]
def check(what,is_,wanted):
    wrong[0] += 1
    if is_ != wanted:
        wrong[1] += 1
        print("  %-50s %02X, should be %02X   WRONG" % (what,is_,wanted))

def main():
    storage = os.path.join(HERE,"build","storage")
    os.makedirs(storage,exist_ok = True)
    emulator = subprocess.Popen([ os.path.join(SOURCE,"..","build","next"),"-headless","-control",str(PORT),"-storage",storage ],
                                stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        for attempt in range(50):
            time.sleep(0.1)
            try: link = control.Link("tcp:localhost:%d" % PORT);break
            except Exception: pass
        def run():
            link.Command("RUN",2)
            control.WaitFrames(link,5)
        def port(p): return int(link.Command("IN","%X" % p)[0:2],16)
        def register(n,v = None): return link.Command("NEXTREG","%X" % n,*([] if v is None else [ "%X" % v ]))
        def read(n): return int(register(n).split()[-1],16)
        def pad(device,x = 128,y = 128,buttons = 0):
            link.Command("REPORT","G","%X" % device,struct.pack("<BBH",x,y,buttons).hex());run()
        def mouse(x = 0,y = 0,wheel = 0,buttons = (0,0,0)):
            link.Command("REPORT","M",0,struct.pack("<hhhBBB",x,y,wheel,*buttons).hex())
        link.Command("PAUSE")
        register(0x82,0xFF);register(0x83,0xFF);register(0x0A,1)

        link.Command("REPORT","D","12340001",PAD.hex());run()
        register(0x05,0x40)                                                         # Left Kempston, right Sinclair 2
        pad(0x12340001);check("Kempston, nothing",port(0x1F),0)
        names = []
        for bit,args in ((1,(255,128)),(2,(0,128)),(4,(128,255)),(8,(128,0))):
            pad(0x12340001,*args);check("Kempston, direction %d" % bit,port(0x1F),bit)
        found = {}
        for n in range(16):
            pad(0x12340001,buttons = 1 << n)
            found[port(0x1F)] = 1 << n
        check("Two fire buttons, 6 bits",sorted(found),[ 0,0x10,0x20 ]) if sorted(found) != [ 0,0x10,0x20 ] else check("Fire",1,1)
        fire = found.get(0x10,1)
        register(0x05,0x48)                                                         # Mega Drive on $1F
        seen = set()
        for n in range(16): pad(0x12340001,buttons = 1 << n);seen.add(port(0x1F))
        check("Mega Drive, all four buttons",sum(seen),0xF0)
        seen = set()
        for n in range(16): pad(0x12340001,buttons = 1 << n);seen.add(read(0xB2))
        check("and the others in $B2",sum(seen),0x0F)
        register(0x05,0x08)                                                         # Kempston on $37
        pad(0x12340001,255);check("Kempston 2",port(0x37),1)

        def keys(): return [ ~port((0xFF ^ (1 << r)) << 8 | 0xFE) & 31 for r in range(8) ]
        def row(r,bits): return [ bits if i == r else 0 for i in range(8) ]
        def same(what,wanted):
            got = keys();check(what,int("".join("%02X" % k for k in got),16),int("".join("%02X" % k for k in wanted),16))
        pads = ((255,128),(0,128),(128,255),(128,0),(128,128,fire))
        for value,name,wanted in ((0xC0,"Sinclair 1",((4,8),(4,16),(4,4),(4,2),(4,1))),
                                  (0x00,"Sinclair 2",((3,2),(3,1),(3,4),(3,8),(3,16))),
                                  (0x80,"Cursor",((4,4),(3,16),(4,16),(4,8),(4,1)))):
            register(0x05,value)
            for p,w in zip(pads,wanted): pad(0x12340001,*p);same("%s %s" % (name,p),row(*w))
        register(0x05,0xC8)                                                         # Keys chosen for it
        for reg,v in ((0x28,0x80),(0x29,0),(0x2B,0x3A),(0x2B,0x35)): register(reg,v)
        pad(0x12340001,255);same("Right is M",row(7,4))
        pad(0x12340001,0);same("Left is DELETE",[ 1,0,0,0,1,0,0,0 ])
        check("and is in $B1",read(0xB1),0x80)
        register(0x68,0x10);same("which can be alone",[ 0 ] * 8);register(0x68,0)

        register(0x05,0x40)
        link.Command("REPORT","D","12340002",PAD.hex())
        pad(0x12340001);pad(0x12340002,255);same("The second pad is the right",row(3,2))
        link.Command("REPORT","U","12340001");link.Command("REPORT","U","12340002");run()
        link.Command("KEYS",0,"5E62");run();check("The numeric pad",port(0x1F),0x11)
        link.Command("KEYS",0);run()

        x,y,b = port(0xFBDF),port(0xFFDF),port(0xFADF)
        check("The mouse, no buttons",b & 15,15)
        mouse(30,60);check("Right 30",(port(0xFBDF) - x) & 255,10);check("and down 60",(port(0xFFDF) - y) & 255,(-20) & 255)
        register(0x0A,2);mouse(-60,0);check("Left, half as fast",(port(0xFBDF) - x) & 255,0)
        register(0x0A,1)
        for buttons,wanted in (((1,0,0),13),((0,1,0),11),((0,0,1),14)):
            mouse(buttons = buttons);check("Buttons %s" % (buttons,),port(0xFADF) & 15,wanted)
        register(0x0A,9);check("Swapped",port(0xFADF) & 15,13);register(0x0A,1)
        b = port(0xFADF);mouse(wheel = -3);check("The wheel",((port(0xFADF) - b) >> 4) & 15,3)
        link.Close()
    finally: emulator.kill()
    print("Input : %d results, %d wrong" % tuple(wrong))
    return 1 if wrong[1] else 0

if __name__ == "__main__": sys.exit(main())
