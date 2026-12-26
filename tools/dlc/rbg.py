"""Rock Band 2 Wii guitars: meshes and pictures."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct,sys,glob,os
sys.path.insert(0,HERE)
import milo,numpy as np
from PIL import Image
B=WORK+'rb2/f/char/instruments/guitar/'
class M: pass
def trans(r):
    v=r.u32(); l=np.array(r.f(12),'f4'); w=np.array(r.f(12),'f4'); c=r.u32(); t=r.str(); k=r.u8(); p=r.str(); return l,w,p
def spot(b):
    r=milo.R(b); r.take(17); l=np.array(r.f(12),'f4'); w=np.array(r.f(12),'f4'); r.u32(); r.str(); r.u8(); return l,w,r.str()
def mesh(b):
    r=milo.R(b); m=M(); m.rev=r.u32(); r.take(13); m.local,m.world,m.parent=trans(r)
    r.u32(); m.show=r.u8(); m.sphere=r.f(4); m.order=r.f(); m.mat=r.str(); m.owner=r.str(); m.mut=r.u32(); m.vol=r.u32(); m.bsp=r.u8(); n=r.u32()
    x=r.take(1) if b[r.o:r.o+1]==b'\0' and False else None
    d=np.dtype([('p','<f4',3),('n','<f4',3),('w','<f4',4),('uv','<f4',2),('b','<u2',4),('t','<f4',4)]); assert d.itemsize==72
    m.v=np.frombuffer(b,d,n,r.o).copy(); r.o+=72*n; f=r.u32(); m.f=np.frombuffer(b,'<u2',3*f,r.o).reshape(f,3).copy(); r.o+=6*f
    m.groups=list(r.take(r.u32())); m.nb=r.u32(); m.bones=[(r.str(),np.array(r.f(12),'f4')) for _ in range(m.nb)]; m.left=len(b)-r.o; return m
def cmpr(d,w,h):
    out=np.zeros((h,w,4),'u1'); o=0
    for Y in range(0,h,8):
        for X in range(0,w,8):
            for sy,sx in((0,0),(0,4),(4,0),(4,4)):
                a,b=struct.unpack_from('>HH',d,o); bits,=struct.unpack_from('>I',d,o+4); o+=8
                e=lambda c:np.array([(c>>11)*255//31,(c>>5&63)*255//63,(c&31)*255//31,255])
                p=[e(a),e(b)]; p+=[(2*p[0]+p[1])//3,(p[0]+2*p[1])//3] if a>b else [(p[0]+p[1])//2,np.array([0,0,0,0])]
                for i in range(16):
                    y,x=Y+sy+i//4,X+sx+i%4
                    if y<h and x<w: out[y,x]=p[bits>>(30-2*i)&3]
    return out
if __name__=='__main__':
    for n in ['stratocaster01','telecaster01']:
        x=milo.parse(open(B+f'{n}/gen/{n}_resource.milo_wii','rb').read())
        for (c,k),b in zip(x.entries,x.bodies):
            if c=='Mesh':
                m=mesh(b); print(k,m.mat,m.parent,len(m.v),len(m.f),len(m.groups),[q for q,_ in m.bones],m.left,m.v['p'].min(0).round(2),m.v['p'].max(0).round(2),'mat',m.local.round(2).tolist())
            if c=='Trans' and ('fret01' in k or 'fret20' in k or k in('bone_nut.mesh','bone_bridge.mesh','bone_guitar.mesh','bone_target_strum.mesh','bone_guitar_lh_mod.mesh')):

                l,w,p=spot(b); print(k,p,l.round(2).tolist(),w[9:].round(2).tolist())
        for (c,k),b in zip(x.entries,x.bodies):
            if c=='Mat': print(k,b)
    for f in sorted(glob.glob(B+'stratocaster01/paint/gen/*'))+sorted(glob.glob(B+'textures/**/*',recursive=True))[:20]:
        if os.path.isfile(f): d=open(f,'rb').read(); print(f[len(B):],len(d),d[:32].hex(' ',4))
