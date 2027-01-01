"""RB2 Wii archive: rb2.py ls <regex> | get <name> <out>"""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct,sys,re
S=os.environ.get("DLC_RB2",WORK+"rb2/x/files").replace("\\","/").rstrip("/")+"/gen/" # the disc's files
def plain(d):
    k=struct.unpack_from("<i",d)[0]; o=bytearray(len(d)-4)
    for i in range(4,len(d)):
        k=(k-(k//0x1f31d if k>=0 else -((-k)//0x1f31d))*0x1f31d)*0x41a7-(k//0x1f31d if k>=0 else -((-k)//0x1f31d))*0xb14
        if k<=0:k+=0x7fffffff
        o[i-4]=d[i]^(k&255)
    return bytes(o)
def table():
    d=plain(open(S+"main_wii.hdr","rb").read()); p=0
    def w():
        nonlocal p; v=struct.unpack_from("<I",d,p)[0]; p+=4; return v
    ver=w(); w(); n=w(); sizes=[w() for _ in range(n)]; m=w()
    for _ in range(m): l=w(); p+=l
    ns=w(); blob=d[p:p+ns]; p+=ns; k=w(); offs=[w() for _ in range(k)]
    name=lambda i: "" if i>=len(offs) or not offs[i] else blob[offs[i]:blob.index(b"\0",offs[i])].decode("latin1")
    c=w(); out=[]
    for _ in range(c):
        at,=struct.unpack_from("<Q",d,p); f,dr,sz,us=struct.unpack_from("<iiII",d,p+8); p+=24
        out.append((name(dr)+"/"+name(f),at,sz,us))
    return ver,sizes,out
def read(e,sizes):
    at=e[1]
    for i,s in enumerate(sizes):
        if at<s: break
        at-=s
    f=open(S+f"main_wii_{i}.ark","rb"); f.seek(at); return f.read(e[2])
if __name__=="__main__":
    v,sizes,t=table()
    if sys.argv[1]=="ls":
        print(v,sizes,len(t))
        for e in t:
            if re.search(sys.argv[2],e[0],re.I): print(e)
    else: open(sys.argv[3],"wb").write(read(next(e for e in t if e[0]==sys.argv[2]),sizes))
