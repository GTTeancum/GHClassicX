"""Stratocasters and Telecasters of Rock Band 2's as GH2 guitars, each finish a scene of its own on GH2's Les Paul."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import os,struct,sys
sys.path.insert(0,HERE)
import gh2,milo,m28,rbg,numpy as np
from PIL import Image
from milo import ps,pu
S=WORK
BASE=milo.parse(gh2.read('char/og/guitars/gen/guitar_sg.milo_ps2',own=True))
base=dict(zip([n for _,n in BASE.entries],BASE.bodies))
def picture(path):
    d=open(path,'rb').read(); w,h=struct.unpack_from('<HH',d,7); first=w*h//2; mips=d[6]; size=sum(first>>2*k for k in range(mips+1))
    a=rbg.cmpr(d[32:],w,h)[...,:3].astype('f4')/255
    b=rbg.cmpr(d[32+size:],w,h)[...,1].astype('f4')/255 if len(d)>=32+size+first else None
    return a,b
def big(a,n=256): return np.asarray(Image.fromarray((a*255).astype('u1')).resize((n,n),Image.BILINEAR)).astype('f4')/255
def painted(model,finish,first,second,shade=1.0):
    f=rbg.B+f'{model}/{finish}/gen/'; diff=[q for q in os.listdir(f) if '_mask' not in q][0]
    a,which=picture(f+diff); m,_=picture(f+f'{model}_{finish}_mask.bmp_wii'); m=big(m[...,1])[...,None]; which=big(which)[...,None]
    c=lambda h:np.array([int(h[i:i+2],16)/255 for i in (0,2,4)],'f4')
    tint=c(first)*(1-which)+c(second)*which
    return np.clip(a*(tint*(1-m)+m)*shade,0,1)
def tex(name,rgb):
    im=Image.fromarray((rgb*255).round().astype('u1')).quantize(256,Image.MEDIANCUT,dither=Image.FLOYDSTEINBERG)
    w,h=im.size; pal=np.array(im.getpalette()[:768]+[0]*768,'u1')[:768].reshape(256,3); pal=np.concatenate([pal,np.full((256,1),128,'u1')],1)
    px=np.asarray(im).astype('u1')
    o=base['sg_cherry.tex']; r=milo.R(o); r.take(13); r.take(12); src=r.str(); tail=o[r.o:r.o+9]; r.o+=9
    head=bytearray(o[r.o:r.o+32]); order,=struct.unpack_from('<I',head,2)
    # The palette's entries 8 to 15 and 16 to 23 of each 32 change places, as the PS2 keeps them.
    q=pal.copy()
    for k in range(0,256,32): q[k+8:k+16],q[k+16:k+24]=pal[k+16:k+24].copy(),pal[k+8:k+16].copy()
    struct.pack_into('<HHH',head,7,w,h,w); head[6]=0; struct.pack_into('<I',head,2,order&~4)
    return o[:13]+struct.pack('<3I',w,h,8)+ps(name.replace('.tex','.png'))+tail+bytes(head)+(q if SWAP else pal).tobytes()+px.tobytes()
SWAP=True
def mat(like,tex_name,next_name=''):
    b=base[like]; r=milo.R(b); at=b.index(b'.tex')+4
    n=at
    while struct.unpack_from('<I',b,n-4-0)[0]!=0 and False: n-=1
    i=next(i for i in range(at) if struct.unpack_from('<I',b,i)[0]==at-i-4)
    k,=struct.unpack_from('<I',b,at)
    return b[:i]+ps(tex_name)+ps(next_name)+b[at+4+k:]
def body(m,verts,faces,mat_name,local,parent,order=None,show=1,own=None):
    faces=np.asarray(faces); groups=[64]*(len(faces)//64)+([len(faces)%64] if len(faces)%64 else [])
    c=(verts[:,:3].min(0)+verts[:,:3].max(0))/2; rad=float(np.linalg.norm(verts[:,:3]-c,axis=1).max())
    s=b''
    a=0
    for g in groups:
        f=faces[a:a+g]; a+=g; s+=pu(g)+pu(3*g)+b''.join(pu(3*i) for i in range(1,g+1))+f.astype('<u2').tobytes()
    return (pu(28)+m.head+pu(9)+local.astype('<f4').tobytes()+m.world.astype('<f4').tobytes()+pu(0)+ps('')+b'\0'+ps(parent)+pu(3)+bytes([show])+struct.pack('<5f',*c,rad,m.order if order is None else order)
        +ps(mat_name)+ps(own)+pu(0)+pu(1)+b'\0'+pu(len(verts))+verts.astype('<f4').tobytes()+pu(len(faces))+faces.astype('<u2').tobytes()+pu(len(groups))+bytes(groups)+pu(0)+s)
def twelve(p,n,uv): return np.concatenate([p,n,np.ones((len(p),4),'f4'),uv],1).astype('f4')
SCALE,MOVE=1.12,np.array([.59,-.70,-6.3],'f4') # Rock Band's guitars on GH2's neck: by where fret 1, the strings and the strap end are
def guitar(model,name,pic,out):
    x=milo.parse(open(rbg.B+f'{model}/gen/{model}_resource.milo_wii','rb').read())
    ms={n:rbg.mesh(b) for (c,n),b in zip(x.entries,x.bodies) if c=='Mesh'}
    main=next(m for n,m in ms.items() if 'strings' not in n); L=main.local.reshape(4,3)
    g=m28.read(base['guitar.mesh']); local=np.array([0,-1,0,1,0,0,0,0,1,*(SCALE*L[3]+MOVE)],'f4')
    p=main.v['p']*SCALE; v=twelve(p,main.v['n'],main.v['uv'])
    # strings: all their sheets, in the body's space
    sv=[];sf=[];k=0
    root=next(m for n,m in ms.items() if n.endswith('strings.mesh'))
    for n,m in ms.items():
        if 'strings' not in n: continue
        q=m.v['p']+root.local[9:]
        sv.append(twelve(q*SCALE,m.v['n'],m.v['uv'])); sf.append(m.f.astype('i4')+k); k+=len(m.v)
    sv=np.concatenate(sv); sf=np.concatenate(sf)
    # star power's fire: what of the body faces the crowd, a little before it, its picture laid flat over it
    t=p[main.f]; no=np.cross(t[:,1]-t[:,0],t[:,2]-t[:,0]); no/=np.maximum(np.linalg.norm(no,axis=1,keepdims=True),1e-9)
    mean=main.v['n'][main.f].mean(1); front=np.where((mean[:,1]*FRONT>.8)&(t[...,2].max(1)<2)&(t[...,1].mean(1)*FRONT>.4))[0]
    ids,inv=np.unique(main.f[front],return_inverse=True); ff=inv.reshape(-1,3); q=p[ids].copy(); q[:,1]=(np.abs(q[:,1]).max()+.12)*FRONT
    fire0=m28.read(base['guitar_fire.mesh']); A=np.c_[fire0.verts[:,[0,2]],np.ones(len(fire0.verts))]; k,*_=np.linalg.lstsq(A,fire0.verts[:,10:],rcond=None)
    lo,hi=q[:,[0,2]].min(0),q[:,[0,2]].max(0); f0,f1=fire0.verts[:,[0,2]].min(0),fire0.verts[:,[0,2]].max(0)
    uv=np.c_[(q[:,[0,2]]-lo)/(hi-lo)*(f1-f0)+f0,np.ones(len(q))]@k
    fv=twelve(q,np.tile([0,FRONT,0],(len(q),1)),uv)
    # its shadow: the body with near verts as one
    cell=np.round(p/1.3).astype(int); u,first,inv=np.unique(cell,axis=0,return_index=True,return_inverse=True); inv=inv.reshape(-1)
    sh=inv[main.f]; sh=sh[(sh[:,0]!=sh[:,1])&(sh[:,1]!=sh[:,2])&(sh[:,0]!=sh[:,2])]; sh=np.unique(np.sort(sh,1),axis=0,return_index=True)[1]
    sf2=inv[main.f]; sf2=sf2[(sf2[:,0]!=sf2[:,1])&(sf2[:,1]!=sf2[:,2])&(sf2[:,0]!=sf2[:,2])][sh]; shv=v[first]
    # The menu hangs a guitar by its own origin: GH2's is by the bridge. On stage it stays where it was.
    R=local[:9].reshape(3,3); d=(local[9:]-g.local[9:])@R.T; print('origin moved',d.round(2),'turned as GH2 has it',np.abs(R-g.local[:9].reshape(3,3)).max().round(3))
    for q in (v,sv,fv,shv): q[:,:3]+=d
    local=np.r_[local[:9],g.local[9:]].astype('f4')
    d=milo.Dir(); d.version=24; d.cls=BASE.cls; d.name=name; d.hash=BASE.hash; d.root=BASE.root; d.entries=[]; d.bodies=[]
    add=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(b))
    own=name+'.mat'; I=np.array([1,0,0,0,1,0,0,0,1,0,0,0],'f4')
    new={'guitar.mesh':body(g,v,main.f,own,local,'bone_pos_guitar.mesh',own='guitar.mesh'),
     'guitar_strings.mesh':body(m28.read(base['guitar_strings.mesh']),sv,sf,'guitar_strings.mat',I,'guitar.mesh',own='guitar_strings.mesh'),
     'guitar_fire.mesh':body(fire0,fv,ff,own,I,'guitar.mesh',show=0,own='guitar_fire.mesh'),
     'shadow_guitar.mesh':body(m28.read(base['shadow_guitar.mesh']),shv,sf2,'shadow.mat',local,'bone_pos_guitar.mesh',own='shadow_guitar.mesh')}
    add('Tex',name+'.tex',tex(name+'.tex',pic))
    for (c,n),b in zip(BASE.entries,BASE.bodies):
        if n in ('sg_platinum.tex','sg_cherry.tex','guitar_strings.tex','guitar_sg_cherry.mat','guitar_sg_platinum.mat'): continue
        if n in new: b=new[n]
        add(c,n,b)
    add('Mat',own,mat('guitar_sg_cherry.mat',name+'.tex','guitar_sg_platinum_1.mat'))
    b=milo.write(d); open(out,'wb').write(b)
    print(name,len(b)>>10,'KB, body',len(v),len(main.f),'strings',len(sf),'fire',len(ff),'shadow',len(sf2),'box',v[:,:3].min(0).round(1),v[:,:3].max(0).round(1))
FRONT=1
FINISHES={ # model, finish, first colour, second, words, about
 'strat_red':('stratocaster01','paint','c4201c','f3ead2','Fiesta Red'),
 'strat_blue':('stratocaster01','paint','5fa8c4','f3efe4','Sonic Blue'),
 'strat_black':('stratocaster01','paint','191919','f4f0e6','Black'),
 'strat_burst':('stratocaster01','sunburstblack','e8902a','3a0f08','Sunburst'),
 'strat_ash':('stratocaster01','woodash','e8c48a','f0e9d8','Natural Ash'),
 'tele_butter':('telecaster01','paint','ecb65c','1a1a1a','Butterscotch Blonde'),
 'tele_red':('telecaster01','paint','a81220','f4efe2','Candy Red'),
 'tele_green':('telecaster01','paint','8cc8a8','f4f0e2','Seafoam Green'),
 'tele_burst':('telecaster01','sunburstwhite','eca43c','4a1408','Sunburst'),
 'tele_ash':('telecaster01','woodash','d8a868','262019','Natural Ash')}
if __name__=='__main__':
    pack=sys.argv[1]; os.makedirs(S+'pack/guitars',exist_ok=True); sheet=Image.new('RGB',(256*5,512))
    for i,(k,(m,f,a,b,_)) in enumerate(FINISHES.items()):
        p=painted(m,f,a,b); sheet.paste(Image.fromarray((p*255).astype('u1')),(256*(i%5),256*(i//5)))
        guitar(m,f'{pack}_{k}',p,S+f'pack/guitars/{k}.milo')
    sheet.save(S+'t2.png')
