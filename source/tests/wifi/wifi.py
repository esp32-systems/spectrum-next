#!/usr/bin/env python3
#
#       The WiFi : its AT commands, sent through the UART's ports as a program would, with a server of its own on this
#       computer. It starts build/next itself, or tries the board, which has to reach this computer.
#
#       python3 source/tests/wifi/wifi.py <a 48K ROM, such as Debian's /usr/share/spectrum-roms/opense.rom>
#       python3 source/tests/wifi/wifi.py board <this computer's address on its network>
#
import os,shutil,socket,subprocess,sys,tempfile,threading,time

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__),"../../.."))
sys.path.insert(0,ROOT + "/source/scripts")
import control

PORT = 6578
BIG = bytes(i * 7 & 255 for i in range(4990)) + b"THE VERYND"
got = []

def Serve(server):                                                                  # What it does depends on what it is sent
    while True:
        try: s,_ = server.accept()
        except OSError: return
        threading.Thread(target = Talk,args = (s,),daemon = True).start()

def Talk(s):
    while True:
        data = s.recv(4096)
        if not data: return
        got.append(data)
        if data.startswith(b"BIG"): s.sendall(BIG)
        elif data.startswith(b"BYE"): s.close();return
        else: s.sendall(b"echo " + data)

def Send(link,text): 
    for b in (text if isinstance(text,bytes) else text.encode()): link.Command("OUT","133B",format(b,"X"))

def Hear(link,until,seconds = 8):                                                   # Everything until this
    heard,end = b"",time.time() + seconds
    while not heard.endswith(until) and time.time() < end:
        if int(link.Command("IN","133B"),16) & 1: heard += bytes([int(link.Command("IN","143B"),16)])
        else: time.sleep(0.01)
    return heard

def Check(what,seen,wanted):
    global failed
    ok = wanted(seen) if callable(wanted) else seen == wanted
    print(("ok      " if ok else "FAILED  ") + what + ("" if ok else " : " + repr(seen[:200])));failed += not ok

BOARD = sys.argv[1:2] == ["board"] and len(sys.argv) == 3
if not BOARD and len(sys.argv) != 2: sys.exit("wifi.py <48K ROM>, or board <address>")
HOST = sys.argv[2] if BOARD else "127.0.0.1"
failed = 0
server = socket.create_server((HOST,0))
threading.Thread(target = Serve,args = (server,),daemon = True).start()
at = '"TCP","%s",%d' % (HOST,server.getsockname()[1])
with tempfile.TemporaryDirectory() as d:
    if not BOARD: shutil.copy(sys.argv[1],d + "/48.rom")
    program = None if BOARD else subprocess.Popen([ROOT + "/build/next","-storage",d,"-headless","-rom","/48.rom","-control",str(PORT)],
            env = dict(os.environ,SDL_VIDEODRIVER = "dummy",SDL_AUDIODRIVER = "dummy"),stdout = subprocess.DEVNULL,stderr = subprocess.DEVNULL)
    try:
        if not BOARD: time.sleep(3)
        x = control.Link(control.DEFAULT_PORT if BOARD else "tcp:localhost:%d" % PORT)
        OK = b"\r\nOK\r\n"
        def Do(text,until = OK): Send(x,text + "\r\n");return Hear(x,until)
        Check("AT, with its echo",Do("AT"),b"AT\r\n" + OK)
        Check("ATE0",Do("ATE0"),b"ATE0\r\n" + OK)
        Check("what isn't a command",Do("AT+WHAT",b"ERROR\r\n"),b"\r\nERROR\r\n")
        Check("its version",Do("AT+GMR"),lambda s : s.startswith(b"AT version:1."))
        Check("its access point",Do("AT+CWJAP?"),lambda s : s.startswith(b'+CWJAP:"Network"'))
        Check("its address",Do("AT+CIFSR"),lambda s : s.startswith(b'+CIFSR:STAIP,"'))
        Check("sending with nothing open",Do("AT+CIPSEND=3",b"ERROR\r\n"),b"link is not valid\r\n\r\nERROR\r\n")
        Check("connecting",Do("AT+CIPSTART=" + at),b"CONNECT\r\n" + OK)
        Check("and again",Do("AT+CIPSTART=" + at,b"ERROR\r\n"),b"ALREADY CONNECTED\r\n\r\nERROR\r\n")
        Check("ready to send",Do("AT+CIPSEND=5",b"> "),OK + b"> ")
        Send(x,"hello")
        Check("sent, and the answer",Hear(x,b"echo hello"),b"\r\nRecv 5 bytes\r\n\r\nSEND OK\r\n\r\n+IPD,10:echo hello")
        Check("the server had it",got[-1],b"hello")
        Do("AT+CIPSEND=3",b"> ");Send(x,"BIG")
        heard,whole = Hear(x,BIG[-10:],30),b""
        rest = heard[heard.index(b"SEND OK\r\n") + 9:] if b"SEND OK\r\n" in heard else b""
        while rest.startswith(b"\r\n+IPD,"):
            count,rest = rest[7:].split(b":",1);whole += rest[:int(count)];rest = rest[int(count):]
        Check("5000 bytes, more than its queue",whole,BIG)
        Do("AT+CIPSEND=3",b"> ");Send(x,"BYE")
        Check("the other end closes it",Hear(x,b"CLOSED\r\n"),lambda s : s.endswith(b"SEND OK\r\nCLOSED\r\n"))
        Check("five connections",Do("AT+CIPMUX=1"),OK)
        Check("the first",Do("AT+CIPSTART=0," + at),b"0,CONNECT\r\n" + OK)
        Check("the fourth",Do("AT+CIPSTART=3," + at),b"3,CONNECT\r\n" + OK)
        Do("AT+CIPSEND=3,2",b"> ");Send(x,"ab")
        Check("an answer says whose it is",Hear(x,b"echo ab"),lambda s : s.endswith(b"\r\n+IPD,3,7:echo ab"))
        Check("closing one",Do("AT+CIPCLOSE=3"),b"3,CLOSED\r\n" + OK)
        Check("closing the rest",Do("AT+CIPCLOSE=5"),b"0,CLOSED\r\n" + OK)
        Check("one connection",Do("AT+CIPMUX=0"),OK)
        Check("no such server",Do('AT+CIPSTART="TCP","' + HOST + '",1',b"CLOSED\r\n"),b"\r\nERROR\r\nCLOSED\r\n")
        Check("no UDP",Do('AT+CIPSTART="UDP","' + HOST + '",1',b"ERROR\r\n"),b"\r\nERROR\r\n")
        Check("straight through",Do("AT+CIPMODE=1"),OK)
        Do("AT+CIPSTART=" + at)
        Check("ready for anything",Do("AT+CIPSEND",b">"),OK + b"\r\n>")
        Send(x,"raw")
        Check("the answer has nothing added",b"".join(Hear(x,b"w").replace(b"echo ",b"") for _ in range(1)),b"raw")
        time.sleep(0.6);Send(x,"+++");time.sleep(0.8)
        Check("+++ ends it",Do("AT"),OK)
        Check("ended",Do("AT+CIPCLOSE"),b"CLOSED\r\n" + OK)
    finally:
        if program is not None: program.terminate();program.wait()
sys.exit(1 if failed else 0)
