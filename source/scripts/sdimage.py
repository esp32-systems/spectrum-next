# *******************************************************************************************
# *******************************************************************************************
#
#       Name :      sdimage.py
#       Purpose :   Look in the Next's SD card images, and put files in them.
#       Date :      23rd December 2026
#       Author :    Paul Robson (paul@robsons.org.uk) and claude.ai
#
# *******************************************************************************************
# *******************************************************************************************
#
#       python3 sdimage.py <image> ls [directory]
#       python3 sdimage.py <image> tree [directory]                 everything in it
#       python3 sdimage.py <image> get <file in image> <file>
#       python3 sdimage.py <image> put <file> <file in image>       replaces it, if it is there
#       python3 sdimage.py <image> mkdir <directory>
#       python3 sdimage.py <image> create <megabytes>               a new image, FAT32 (300 or more)
#       python3 sdimage.py <image> copy <other image>               everything in another image
#
#       The image that comes for emulators can't start the Next's own firmware : it says it is
#       FAT32, but has too few clusters for that. Copying it to a new one puts that right.
#
#       The image has a partition table and a FAT16 or FAT32 partition, as the Next's cards do.
#

import sys,os,struct

class Volume(object):
    def __init__(self,name,write = False):
        self.h = open(name,"r+b" if write else "rb")
        mbr = self._read(0,1)
        self.start = struct.unpack("<I",mbr[446+8:446+12])[0]                       # The first partition
        b = self._read(self.start,1)
        self.spc,reserved,self.fats = b[13],struct.unpack("<H",b[14:16])[0],b[16]
        rootEntries = struct.unpack("<H",b[17:19])[0]
        self.fatSize = struct.unpack("<H",b[22:24])[0]
        self.fat32 = self.fatSize == 0
        if self.fat32: self.fatSize = struct.unpack("<I",b[36:40])[0]
        total = struct.unpack("<H",b[19:21])[0] or struct.unpack("<I",b[32:36])[0]
        self.fatAt = self.start + reserved
        self.rootAt = self.fatAt + self.fats * self.fatSize                         # (FAT16)
        self.rootSectors = (rootEntries * 32 + 511) // 512
        self.dataAt = self.rootAt + self.rootSectors
        self.clusters = (total - (self.dataAt - self.start)) // self.spc
        self.root = struct.unpack("<I",b[44:48])[0] if self.fat32 else 0
        raw = self._read(self.fatAt,self.fatSize)
        self.width = 4 if self.fat32 else 2
        self.fat = list(struct.unpack("<%d%s" % (len(raw) // self.width,"I" if self.fat32 else "H"),raw))
        self.end = 0x0FFFFFF8 if self.fat32 else 0xFFF8
        self.changed = set()                                                        # Sectors of the FAT to write
        self.next = 2                                                               # Where to look for a free cluster

    def _read(self,sector,count):
        self.h.seek(sector * 512)
        return self.h.read(count * 512)

    def _write(self,sector,data):
        self.h.seek(sector * 512)
        self.h.write(data)

    def _where(self,cluster):
        return self.dataAt + (cluster - 2) * self.spc

    def chain(self,cluster):
        out = []
        while 2 <= cluster < self.end:
            out.append(cluster)
            cluster = self.fat[cluster] & 0x0FFFFFFF
        return out

    def link(self,cluster,value):
        self.fat[cluster] = value
        self.changed.add(cluster * self.width // 512)

    def allocate(self,count):
        """A chain of new clusters."""
        out = []
        while len(out) < count:
            if self.next >= self.clusters + 2: raise SystemExit("The image is full")
            if self.fat[self.next] == 0: out.append(self.next)
            self.next += 1
        for n,c in enumerate(out):
            self.link(c,out[n+1] if n + 1 < count else self.end | 7)
        return out

    def readDir(self,cluster):
        """The sectors a directory is in, and its bytes. Cluster 0 is the root."""
        if cluster == 0 and not self.fat32:
            sectors = list(range(self.rootAt,self.rootAt + self.rootSectors))
        else:
            sectors = [ self._where(c) + n for c in self.chain(cluster or self.root) for n in range(self.spc) ]
        return sectors,b"".join(self._read(s,1) for s in sectors)

    def entries(self,cluster):
        """(name, short name, attributes, cluster, size, offset) of everything in a directory."""
        data,long,out = self.readDir(cluster)[1],{},[]
        for at in range(0,len(data),32):
            e = data[at:at+32]
            if e[0] == 0: break
            if e[0] == 0xE5: long = {};continue
            if e[11] == 0x0F:
                long[e[0] & 0x1F] = e[1:11] + e[14:26] + e[28:32]
                continue
            short = e[:8].decode("latin-1").rstrip()
            ext = e[8:11].decode("latin-1").rstrip()
            short = short + ("." + ext if ext else "")
            name = b"".join(long[n] for n in sorted(long)).decode("utf-16-le").split("\0")[0] if long else short
            long = {}
            if e[11] & 8: continue                                                  # The volume's name
            first = struct.unpack("<H",e[26:28])[0] | (struct.unpack("<H",e[20:22])[0] << 16 if self.fat32 else 0)
            out.append((name,short,e[11],first,struct.unpack("<I",e[28:32])[0],at))
        return out

    def find(self,path):
        """The entry for a path, None if it isn't there. The root's is made up."""
        entry = ("/","",0x10,0,0,-1)
        for part in [ p for p in path.split("/") if p ]:
            if not entry[2] & 0x10: return None
            match = [ e for e in self.entries(entry[3]) if part.lower() in (e[0].lower(),e[1].lower()) ]
            if not match: return None
            entry = match[0]
        return entry

    def get(self,entry):
        data = b"".join(self._read(self._where(c),self.spc) for c in self.chain(entry[3]))
        return data[:entry[4]]

    def _shortName(self,name,used):
        base,dot,ext = name.upper().rpartition(".")
        if not dot: base,ext = ext,""
        keep = lambda s: "".join(c for c in s if c.isalnum() or c in "_-!#$%&'()@^`{}~")
        b,x = keep(base),keep(ext)[:3]
        plain = b + ("." + x if x else "") == name.upper() and len(b) <= 8 and len(ext) <= 3
        if not plain:
            n = 1
            while True:
                tail = "~%d" % n
                b2 = b[:8-len(tail)] + tail
                if b2 + ("." + x if x else "") not in used: break
                n += 1
            b = b2
        return (b.ljust(8) + x.ljust(3)).encode("latin-1"),plain and name == name.upper()

    def add(self,directory,name,attributes,cluster,size):
        """A new entry in a directory (its cluster)."""
        used = [ e[1].upper() for e in self.entries(directory) ]
        short,plain = self._shortName(name,used)
        total = 0
        for c in short: total = (((total & 1) << 7) + (total >> 1) + c) & 0xFF
        new = b""
        if not plain:
            text = name.encode("utf-16-le")
            if len(text) % 26: text = (text + b"\0\0").ljust((len(text) + 25) // 26 * 26,b"\xFF")
            parts = [ text[n:n+26] for n in range(0,len(text),26) ]
            for n in range(len(parts),0,-1):
                p = parts[n-1]
                new += bytes([ n | (0x40 if n == len(parts) else 0) ]) + p[:10] + b"\x0F\0" + bytes([ total ]) + \
                       p[10:22] + b"\0\0" + p[22:]
        date = ((2026 - 1980) << 9) | (12 << 5) | 23
        new += short + bytes([ attributes ]) + b"\0" * 8 + struct.pack("<HHHHI",cluster >> 16,0,date,cluster & 0xFFFF,size)
        sectors,data = self.readDir(directory)
        need,run,at = len(new) // 32,0,None
        for n in range(0,len(data),32):                                             # Room for all of it together
            run = run + 1 if data[n] in (0,0xE5) else 0
            if run == need: at = n - (need - 1) * 32;break
        if at is None:
            if directory == 0 and not self.fat32: raise SystemExit("The root directory is full")
            last,extra = self.chain(directory or self.root)[-1],self.allocate(1)[0]
            self.link(last,extra)
            self._write(self._where(extra),b"\0" * 512 * self.spc)
            return self.add(directory,name,attributes,cluster,size)
        self.store(sectors,data,at,new)

    def store(self,sectors,data,at,new):
        data = data[:at] + new + data[at+len(new):]
        for n in range(at // 512,(at + len(new) - 1) // 512 + 1):
            self._write(sectors[n],data[n*512:n*512+512])

    def put(self,path,data,finish = True):
        parent,name = path.strip("/").rpartition("/")[::2]
        folder = self.find(parent)
        if folder is None or not folder[2] & 0x10: raise SystemExit("No directory /%s in the image" % parent)
        size = self.spc * 512
        old = self.find(path)
        if old is not None and old[2] & 0x10: raise SystemExit("%s is a directory" % path)
        if old is not None:
            for c in self.chain(old[3]): self.link(c,0)
        chain = self.allocate((len(data) + size - 1) // size)
        for n,c in enumerate(chain):
            self._write(self._where(c),data[n*size:(n+1)*size].ljust(size,b"\0"))
        first = chain[0] if chain else 0
        if old is None:
            self.add(folder[3],name,0x20,first,len(data))
        else:
            sectors,raw = self.readDir(folder[3])
            e = bytearray(raw[old[5]:old[5]+32])
            e[20:22],e[26:28] = struct.pack("<H",first >> 16),struct.pack("<H",first & 0xFFFF)
            e[28:32] = struct.pack("<I",len(data))
            self.store(sectors,raw,old[5],bytes(e))
        if finish: self.finish()

    def mkdir(self,path):
        if self.find(path) is not None: return
        parent,name = path.strip("/").rpartition("/")[::2]
        folder = self.find(parent)
        if folder is None: raise SystemExit("No directory /%s in the image" % parent)
        c = self.allocate(1)[0]
        date = ((2026 - 1980) << 9) | (12 << 5) | 23
        dot = lambda n,to: n.ljust(11) + b"\x10" + b"\0" * 8 + struct.pack("<HHHHI",to >> 16,0,date,to & 0xFFFF,0)
        self._write(self._where(c),(dot(b".",c) + dot(b"..",folder[3])).ljust(512 * self.spc,b"\0"))
        self.add(folder[3],name,0x10,c,0)
        self.finish()

    def finish(self):
        """Write what has changed of the FAT, to each copy."""
        per = 512 // self.width
        for s in self.changed:
            data = struct.pack("<%d%s" % (per,"I" if self.fat32 else "H"),*self.fat[s*per:s*per+per])
            for n in range(self.fats): self._write(self.fatAt + n * self.fatSize + s,data)
        self.changed = set()
        self.h.flush()

    def copy(self,other,path = ""):
        for e in other.entries(other.find(path)[3]):
            if e[0] in (".",".."): continue
            full = path + "/" + e[0]
            if e[2] & 0x10:
                self.mkdir(full)
                self.copy(other,full)
            else:
                self.put(full,other.get(e),False)
        self.finish()

def create(name,megabytes):
    """An empty image : one FAT32 partition, starting 1MB in."""
    start,total = 2048,megabytes * 2048 - 2048
    spc = 8 if megabytes <= 8192 else 16                                            # 4K clusters, so there are enough
    reserved,fats = 32,2
    fatSize = ((total - reserved) // spc * 4 + 8 + 511) // 512
    clusters = (total - reserved - fats * fatSize) // spc
    if clusters < 65525: raise SystemExit("Too small for FAT32 : 300MB or more")
    with open(name,"wb") as h:
        h.truncate(megabytes * 1024 * 1024)
        entry = bytes([ 0x80,0xFE,0xFF,0xFF,0x0C,0xFE,0xFF,0xFF ]) + struct.pack("<II",start,total)
        h.write((b"\0" * 446 + entry).ljust(510,b"\0") + b"\x55\xAA")
        boot = b"\xEB\x58\x90MSWIN4.1" + struct.pack("<HBHBHHBHHHII",512,spc,reserved,fats,0,0,0xF8,0,63,255,start,total)
        boot += struct.pack("<IHHIHH",fatSize,0,0,2,1,6) + b"\0" * 12
        boot += struct.pack("<BBBI",0x80,0,0x29,0x20261223) + b"NEXT       FAT32   "
        info = (b"RRaA".ljust(484,b"\0") + b"rrAa" + b"\xFF" * 8).ljust(510,b"\0") + b"\x55\xAA"
        for at in (0,6):
            h.seek((start + at) * 512)
            h.write(boot.ljust(510,b"\0") + b"\x55\xAA" + info)
        for n in range(fats):
            h.seek((start + reserved + n * fatSize) * 512)
            h.write(struct.pack("<III",0x0FFFFFF8,0x0FFFFFFF,0x0FFFFFFF))

def show(volume,path,deep):
    entry = volume.find(path)
    if entry is None: raise SystemExit("No %s in the image" % path)
    for e in sorted(volume.entries(entry[3]),key = lambda e: e[0].lower()):
        if e[0] in (".",".."): continue
        full = path.rstrip("/") + "/" + e[0]
        print("%10s  %s" % ("" if e[2] & 0x10 else e[4],full if deep else e[0]) + ("/" if e[2] & 0x10 else ""))
        if deep and e[2] & 0x10: show(volume,full,True)

def main(args):
    if len(args) < 2: raise SystemExit(__doc__ or "python3 sdimage.py <image> ls|tree|get|put|mkdir ...")
    image,command,rest = args[0],args[1],args[2:]
    if command == "create": return create(image,int(rest[0]))
    volume = Volume(image,command in ("put","mkdir","copy"))
    if command in ("ls","tree"): show(volume,rest[0] if rest else "/",command == "tree")
    elif command == "get":
        entry = volume.find(rest[0])
        if entry is None: raise SystemExit("No %s in the image" % rest[0])
        with open(rest[1],"wb") as h: h.write(volume.get(entry))
    elif command == "put":
        with open(rest[0],"rb") as h: volume.put(rest[1],h.read())
    elif command == "mkdir": volume.mkdir(rest[0])
    elif command == "copy": volume.copy(Volume(rest[0]))
    else: raise SystemExit("What is %s ?" % command)

if __name__ == "__main__": main(sys.argv[1:])
