# *******************************************************************************************
#
#       Name :      games.py
#       Purpose :   Starts the games and demos on the Next's own card, and checks their pictures
#       Date :      1st January 2027
#       Author :    Claude (Opus 5.6), for Paul Robson
#
# *******************************************************************************************
#
#       games.py [-make] [-sheet <file>] [name ...]
#
#       Each is started by an autoexec.bas on a copy of the card, flat out. The pictures' CRCs are in
#       games.txt : -make writes those, and -sheet makes one picture of them all to look at. It needs
#       /systems/roms/spectrum-next (bootrom.bin and next.img), or ROMS set to where they are.
#
import os,shutil,struct,subprocess,sys,tempfile,zlib
from concurrent.futures import ThreadPoolExecutor

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.join(HERE,"..","..","..")
ROMS = os.environ.get("ROMS",os.path.join(ROOT,"..","roms","spectrum-next"))
SD = os.path.join(ROOT,"source","scripts","sdimage.py")
FRAMES = (1000,2500,6000)
#
#       How each starts (n .nexload, s a snapshot, b BASIC, t a tape), and its file
#
GAMES = dict(bloaters=('n','AngryBloaters/Bloaters.nex'),hott=('n','Halls of The Things/hott.nex'),lom=('n','LordsOfMidnight/lom.nex'),nextipede=('t','NEXTipede/Nextipede.tap'),
 invaders=('b','NextBASIC Invaders/basicInvaders.bas'),nextoid=('n','Nextoid/nextoid.nex'),knight=('n','Night-Knight/Night-Knight-Demo.nex'),orb=('b','Orb/orb.bas'),
 pogie=('s','Pogie/pogie2.snx'),revival=('n','Revival Survival/RevivalSurvival.nex'),santa=('n',"Santa's Pressie/SantasPressie.nex"),theh=('s','THEH/THEHY.snx'),
 tx1696=('n','TX-1696/main.nex'),warhawk=('n','Warhawk/Warhawk.nex'),basnake=('b','baSnake/basnake.bas'),scroll=('n','/demos/scrollnutter/ScrollNutter.nex'),
 spectron=('n','/demos/Spectron 2084/Spectron2084.nex'),daybreak=('n','/demos/WidescreenImageDemo/Daybreak.nex'),show512=('n','/demos/show512/show512.nex'),tilemap=('n','/demos/tilemap/tm.nex'))

def Line(n,b): b+=b'\r'; return struct.pack('>H',n)+struct.pack('<H',len(b))+b
def Autoexec(kind,path):
    if path[0]!='/': path='/games/Next/'+path
    d,f=path.rsplit('/',1); d=d.encode();f=f.encode(); o=Line(10,b'\xA0 "'+d+b'"')
    if kind=='n': o+=Line(20,b'.nexload '+f)
    if kind=='s': o+=Line(20,b'\xA3 "'+f+b'"')
    if kind=='b': o+=Line(20,b'\xEF "'+f+b'"')
    if kind=='t': o+=Line(20,b'.tapein "'+f+b'"')+Line(30,b'\xEF "t:"')+Line(40,b'\xEF ""')
    h=b'PLUS3DOS\x1a\x01\x00'+struct.pack('<I',len(o)+128)+b'\x00'+struct.pack('<HHH',len(o),10,len(o))+b'\0'; h=h.ljust(127,b'\0'); return h+bytes([sum(h)&255])+o

def Sdimage(*words):
    subprocess.run([sys.executable,SD,*words],check=True,capture_output=True)

def Card(name,directory):
    """A copy of the card that starts it."""
    image,auto = os.path.join(directory,"next.img"),os.path.join(directory,"autoexec.bas")
    subprocess.run(["cp","--sparse=always",os.path.join(ROMS,"next.img"),image],check=True)
    with open(auto,"wb") as f: f.write(Autoexec(*GAMES[name]))
    Sdimage(image,"put",auto,"/nextzxos/autoexec.bas")
    if name == "orb":                                                               # It was saved without a line to run from
        orb = os.path.join(directory,"orb.bas"); Sdimage(image,"get","/games/Next/Orb/orb.bas",orb)
        with open(orb,"rb") as f: b = bytearray(f.read())
        b[18:20] = b"\x0a\0"; b[127] = sum(b[:127]) & 255
        with open(orb,"wb") as f: f.write(b)
        Sdimage(image,"put",orb,"/games/Next/Orb/orb.bas")
    roms = os.path.join(directory,"systems","roms","spectrum-next"); os.makedirs(roms)
    shutil.copy(os.path.join(ROMS,"bootrom.bin"),roms)

def Run(work):
    name,frames = work
    with tempfile.TemporaryDirectory() as d:
        Card(name,d); ppm = os.path.join(d,"picture.ppm")
        subprocess.run([os.path.join(ROOT,"build","next"),"-headless","-speed","0","-storage",d,"-frames",str(frames),"-screenshot",ppm],
                       check=True,timeout=100,stdout=subprocess.DEVNULL,env=dict(os.environ,SDL_VIDEODRIVER="dummy",SDL_AUDIODRIVER="dummy"))
        with open(ppm,"rb") as f: return f.read()

def Main(words):
    sheet = None
    if "-sheet" in words: i = words.index("-sheet"); sheet = words[i+1]; del words[i:i+2]
    make = "-make" in words; names = [w for w in words if w != "-make"] or list(GAMES)
    if not os.path.exists(os.path.join(ROMS,"next.img")): print("There is no next.img, so the games weren't tried"); return 0
    work = [(n,f) for n in names for f in FRAMES]
    with ThreadPoolExecutor(5) as pool: pictures = list(pool.map(Run,work))
    crcs = { "%s %d" % w:"%08X" % zlib.crc32(p) for w,p in zip(work,pictures) }
    known,wrong = os.path.join(HERE,"games.txt"),0
    if make:
        with open(known,"w") as f: f.write("".join("%s %s\n" % x for x in crcs.items()))
    else:
        with open(known) as f: right = dict(l.rstrip().rsplit(" ",1) for l in f)
        for k,c in crcs.items():
            if right.get(k) != c: wrong += 1; print("%-20s isn't the picture it was" % k)
    if sheet:
        from PIL import Image,ImageDraw
        import io
        o = Image.new("RGB",(320*6,216*((len(work)+5)//6)))
        for i,(w,p) in enumerate(zip(work,pictures)):
            x,y = i % 6*320,i//6*216; o.paste(Image.open(io.BytesIO(p)).resize((320,200)),(x,y+16)); ImageDraw.Draw(o).text((x+4,y+2),"%s %d" % w)
        o.save(sheet)
    print("%d pictures of %d games and demos, %d wrong" % (len(work),len(names),wrong)); return 1 if wrong else 0

if __name__ == "__main__": sys.exit(Main(sys.argv[1:]))
