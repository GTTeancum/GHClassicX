"""GH2's Mesh 28 taken apart and put together."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct,sys
sys.path.insert(0,HERE)
import milo,numpy as np
class M: pass
def read(b):
    r=milo.R(b); m=M(); m.rev=r.u32(); m.head=r.take(9); m.trev=r.u32(); m.local=np.array(r.f(12),'f4'); m.world=np.array(r.f(12),'f4')
    m.cons=r.u32(); m.target=r.str(); m.keep=r.u8(); m.parent=r.str(); m.drev=r.u32(); m.show=r.u8(); m.sphere=r.f(4); m.order=r.f()
    m.mat=r.str(); m.owner=r.str(); m.mut=r.u32(); m.vol=r.u32(); m.bsp=r.u8(); n=r.u32()
    m.verts=np.frombuffer(b,'<f4',12*n,r.o).reshape(n,12).copy(); r.o+=48*n
    f=r.u32(); m.faces=np.frombuffer(b,'<u2',3*f,r.o).reshape(f,3).copy(); r.o+=6*f
    m.groups=list(r.take(r.u32())); m.at=r.o
    m.bones=[]
    first=r.str() 
    if first:
        names=[first]+[r.str() for _ in range(3)]
        m.bones=[(q,np.array(r.f(12),'f4')) for q in names]
    m.rest=b[r.o:]; return m
def strips(faces,groups):
    out=b'';a=0
    for g in groups:
        f=faces[a:a+g]; a+=g
        out+=struct.pack('<2I',len(f),3*len(f))+struct.pack(f'<{len(f)}H',*[3*(i+1) for i in range(len(f))])+f.astype('<u2').tobytes()
    return out
if __name__=='__main__':
    import gh2
    for g in ['guitar_sg','lespaull']:
        x=milo.parse(gh2.read(f'char/og/guitars/gen/{g}.milo_ps2'))
        for (c,n),b in zip(x.entries,x.bodies):
            if c=='Mesh':
                m=read(b); print(n,m.mat,m.owner,m.parent,'mut',m.mut,m.vol,m.bsp,'v',len(m.verts),'f',len(m.faces),'g',len(m.groups),m.groups[:6],'order',m.order,m.show,m.sphere,[q for q,_ in m.bones],len(m.rest),m.rest[:40].hex(' ',4))
                print('  box',m.verts[:,:3].min(0),m.verts[:,:3].max(0),'uv',m.verts[:,10:].min(0),m.verts[:,10:].max(0),'col',m.verts[:,6:10].min(0),m.verts[:,6:10].max(0)); print('  local',m.local.round(3).tolist())
