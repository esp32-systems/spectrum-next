# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      menu.py
#       Purpose :   Test the menu : its keys, what it changes, choosing files, and keeping settings
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************

import os,sys,shutil,subprocess,time

HERE = os.path.dirname(os.path.abspath(__file__))
SOURCE = os.path.join(HERE,"..","..")
sys.path.insert(0,os.path.join(SOURCE,"scripts"))
import control

PORT = 6656
COLUMNS,ROWS = 46,27
MENU,ENTER,ESCAPE,RIGHT,LEFT,DOWN,UP = 0x144,0x28,0x29,0x4F,0x50,0x51,0x52       # (Ctrl-F11 : 1 is the modifier)
STORAGE = os.path.join(HERE,"build","menu")

wrong = [ 0,0 ]
def check(what,is_,wanted):
    wrong[0] += 1
    if is_ != wanted:
        wrong[1] += 1
        print("  %-40s %s, should be %s   WRONG" % (what,is_,wanted))

class Emulator:
    def __init__(self):
        self.process = subprocess.Popen([ os.path.join(SOURCE,"..","build","next"),"-headless","-control",str(PORT),"-storage",STORAGE ],
                                        stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
        for attempt in range(50):
            time.sleep(0.1)
            try: self.link = control.Link("tcp:localhost:%d" % PORT);break
            except Exception: pass
    def __enter__(self): return self
    def __exit__(self,*a): self.link.Close();self.process.terminate();self.process.wait()
    def key(self,*codes):
        for c in codes:
            self.link.Command("KEYS",c >> 8,"%02X" % (c & 0xFF));time.sleep(0.03)
            self.link.Command("KEYS",0);time.sleep(0.03)
    def menu(self):
        reply = self.link.Command("MENU").split()
        if len(reply) < 2: return None
        t = bytes.fromhex(reply[1]).decode()
        return int(reply[0],16),[ t[i * COLUMNS:(i + 1) * COLUMNS].rstrip() for i in range(ROWS) ]
    def go(self,name):                                                              # Move to an item, giving its value
        for i in range(ROWS):
            row,text = self.menu()
            if text[row][1:].startswith(name): return text[row][1 + len(name):].strip()
            self.key(DOWN)
        raise Exception("No " + name)
    def change(self,name,code = RIGHT):
        self.go(name);self.key(code)
        return self.go(name)

def main():
    shutil.rmtree(STORAGE,ignore_errors = True)
    os.makedirs(os.path.join(STORAGE,"programs"))
    open(os.path.join(STORAGE,"next.img"),"wb").write(bytes(1 << 20))
    open(os.path.join(STORAGE,"other.img"),"wb").write(bytes(1 << 20))
    open(os.path.join(STORAGE,"readme.txt"),"wb").write(b"?")
    header = bytearray(27 + 49152);header[23] = 0x00;header[24] = 0x80;header[25] = 1   # SP $8000, IM 1
    header[27 + 0x4000:27 + 0x4002] = bytes([ 0x00,0x90 ])                          # so it starts at $9000,
    header[27 + 0x5000:27 + 0x5003] = bytes([ 0xF3,0x18,0xFE ])                     # which does nothing
    open(os.path.join(STORAGE,"programs","a.sna"),"wb").write(header)
    with Emulator() as e:
        check("Shut at first",e.menu(),None)
        e.key(MENU);check("Opened",e.menu()[1][0].strip(),"ZX Spectrum Next")
        before = e.link.Command("STATUS");time.sleep(0.1)
        check("The Next has stopped",e.link.Command("STATUS").split()[2],before.split()[2])
        check("The card",e.go("SD card 1"),"next.img");check("No second",e.go("SD card 2"),"None")
        check("Frames",e.change("Frames"),"50Hz");check("Frames",e.change("Frames"),"60Hz")
        check("Register 5",int(e.link.Command("NEXTREG","5").split()[-1],16) & 4,4)
        check("Picture",e.change("Picture"),"Wide (1280)")
        check("Volume",e.change("Volume",LEFT),"60%")
        check("Left joystick",e.change("Left joystick",LEFT),"Chosen keys")
        check("Right joystick",e.change("Right joystick"),"Sinclair 2")
        check("Mouse",e.change("Mouse speed"),"1/2")
        e.go("SD card 2");e.key(ENTER)
        row,text = e.menu()
        check("The files",[ t.strip() for t in text[2:7] ],[ "(none)","programs/","next.img","other.img","readme.txt" ])
        e.key(DOWN,DOWN,DOWN,ENTER);check("Chosen",e.go("SD card 2"),"other.img")
        e.go("Load a program");e.key(ENTER,ENTER)
        check("Only programs",[ t.strip() for t in e.menu()[1][1:5] ],[ "/programs","../","a.sna","" ])
        e.key(DOWN,ENTER);check("It closes",e.menu(),None)
        time.sleep(0.1);check("and runs",e.link.Command("REGS").split()[7],"9001")
        e.key(MENU,MENU);check("Opened and closed",e.menu(),None)
    with Emulator() as e:                                                           # All kept
        e.key(MENU)
        for name,value in (("SD card 2","other.img"),("Frames","60Hz"),("Picture","Wide (1280)"),("Volume","60%"),
                           ("Left joystick","Chosen keys"),("Mouse speed","1/2")): check(name + " kept",e.go(name),value)
        rows = control.Picture(e.link)
        control.SavePNG(os.path.join(HERE,"build","menu.png"),rows)
        e.key(UP,ESCAPE);check("Closed",e.menu(),None)
    print("Menu : %d results, %d wrong" % tuple(wrong))
    return 1 if wrong[1] else 0

if __name__ == "__main__": sys.exit(main())
