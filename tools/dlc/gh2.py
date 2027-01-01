"""Reads a file by name out of the built game library (ADDED first, then GH2's own archive), as the game does."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct,sys,zlib,re
sys.path.insert(0,HERE+"..")
from inventory import Ark
G=os.environ.get("DLC_GAME",WORK+"disc").replace("\\","/").rstrip("/")+"/GEN/" # the prepared game
def fnv(n):
    h=0xcbf29ce484222325
    for c in n.encode("latin1"): h=((h^c)*0x100000001b3)&(2**64-1)
    return h
_h=open(G+"ADDED.HDR","rb").read(); _m,_v,_p,_n=struct.unpack_from("<4I",_h)
added={struct.unpack_from("<Q",_h,16+4*_p+24*i)[0]:struct.unpack_from("<4I",_h,24+4*_p+24*i) for i in range(_n)}
_a=Ark(open(G+"MAIN.HDR","rb").read()); main={e[0].lstrip("./"):e for e in _a.entries}
def read(name,own=False):
    if not own and fnv(name) in added:
        p,at,s,u=added[fnv(name)]; f=open(G+f"ADDED_{p}.ARK","rb")
    else:
        if name not in main: return None
        _,s,u,p,at=main[name]; f=open(G+"MAIN_0.ARK","rb")
    f.seek(at); d=f.read(s)
    if u:
        try: d=zlib.decompress(d,31)
        except zlib.error: d=zlib.decompress(d[:-4],-15) if u else d
    return d
if __name__=="__main__":
    for n in sorted(main):
        if re.search(sys.argv[1],n): print(n,main[n][1:3])
