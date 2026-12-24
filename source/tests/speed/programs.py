# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      programs.py
#       Purpose :   Run real programs from the card, on the board, and see if they keep up
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 programs.py [-p port] [-s directory] [-w seconds] <program on the card> ...
#
#       For each it resets the Next, waits for NextZXOS, and types .nexload in BASIC. After some seconds it
#       presses fire (a pretended USB pad) and space, then measures for 4 seconds. -s saves a picture of
#       each, at a third of its size. The card needs NextZXOS set up, with its
#       welcome turned off (not spaces in the program's own name).
#

import argparse,os,sys,time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0,os.path.join(HERE,"..","..","scripts"))
import control

PAD = "05010905A1010901A10009300931150026FF00750895028102C005091901291015002501750195108102C0"

def wait(link,seconds):                                                             # (It hangs up after 10s of silence.)
    end = time.time() + seconds
    while time.time() < end:
        link.Command("STATUS");time.sleep(max(0,min(1,end - time.time())))

def typed(link,text):
    for c in text:
        control.PressKeys(link,{ " ":"space","\n":"enter",'"':"shift+'" }.get(c,c),0.05);time.sleep(0.13)

def pad(link,x,y,buttons): link.Command("REPORT","G","12340001","%02X%02X%02X%02X" % (x,y,buttons & 255,buttons >> 8))

def small(link,name):                                                               # Every third line and pixel
    rows = []
    for y in range(0,720,3):
        if y > 0: link.Command("LINE","%X" % (y - 1))
        reply = link.Command("LINE","%X" % y)
        if reply == "=": reply = link.Command("LINE","0") if y == 0 else last
        last = reply
        row = b"".join(bytes.fromhex(reply[i+3:i+9]) * int(reply[i:i+3],16) for i in range(0,len(reply),9))
        rows.append(b"".join(row[x:x+3] for x in range(160 * 3,1120 * 3,9)))
    with open(name,"wb") as h: h.write(b"P6\n320 %d\n255\n" % len(rows) + b"".join(rows))

def main():
    parser = argparse.ArgumentParser(description = "Do real programs keep up ?")
    parser.add_argument("-p","--port",default = control.DEFAULT_PORT)
    parser.add_argument("-s","--save");parser.add_argument("-w","--wait",type = float,default = 8)
    parser.add_argument("programs",nargs = "+")
    args = parser.parse_args()
    link = control.Link(args.port)
    link.Command("SPEED","1");link.Command("REPORT","D","12340001",PAD)
    for program in args.programs:
        link.Command("RESET","1");wait(link,15)
        control.PressKeys(link,"n",0.08);wait(link,3)
        typed(link,"cd \"%s\"\n" % os.path.dirname(program).lower());wait(link,1);control.PressKeys(link,"enter",0.1);wait(link,1)
        typed(link,".nexload %s\n" % os.path.basename(program).lower());wait(link,args.wait)
        for i in range(4): pad(link,128,128,0x04);time.sleep(0.3);pad(link,128,128,0);time.sleep(0.7)
        control.PressKeys(link,"space",0.1);wait(link,2)
        a = control.Stats(link);control.Tasks(link);wait(link,4);b = control.Stats(link);tasks = control.Tasks(link)
        us = b[0] - a[0]
        speed = int(link.Command("NEXTREG","7").split()[-1],16) & 3
        print("%-22s %4.1fMHz : %3.0f%% of real speed, %2.0f frames drawn, core 0 %3.0f%%, drawing %3.0f%% of core 1" %
              (os.path.basename(program),3.5 * (1 << speed),(b[1] - a[1]) * 100 / us / (3.5 * (1 << speed)),(b[4] - a[4]) * 1e6 / us,
               (b[2] - a[2]) * 100 / us,tasks.get("video",(1,0))[1] * 100 / us),flush = True)
        if args.save: small(link,os.path.join(args.save,os.path.basename(program).split(".")[0].replace(" ","") + ".ppm"))
    link.Close()

if __name__ == "__main__": main()
