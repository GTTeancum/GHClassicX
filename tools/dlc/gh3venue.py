"""Guitar Hero III's first stage, Backyard Bash, as a venue pack's folder: gh3venue.py <folder of the yard's own files> <out> <a photo of it>
The yard is built round where GH2's small1 has its band, cameras and lights; what is not written here is small1's own,
which the game finds on its disc (port/packs.c, "like")."""
import os,sys,struct,collections,re
import numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; sys.path[:0]=[HERE,HERE+'characters']
sys.path.insert(0,HERE+'..')
import gh2,milo,m28,neo,qb,inventory
from opened import opened
from milo import pu,ps
LIKE='small1'; TOKEN='gh3v_backyard'; INCH=39.37
OFF=np.array([-24.,146.,0.]) # where the middle of the yard's deck goes: small1's band stands about it
MOVED={'4eb40242','3edef6cd','d7bd53f8','a0ba636e','d0d097e1'} # kinds of thing kept about their own middle, placed by the list
LEFT={'119a7955','fbd8bd6b', # the sky and far houses as they are in lightning
 '527fba39','6b65604e','56715710', # the strings of lights in their other state
 '9793378d','71ab574f','58001ab1','c79f0831','37f8b4d3','4fdbccc6', # what the encore brings
 'fe267dfa','95416cff','4412be79','dadc2420','43d5759a','02ff0a1b','9bf65ba1', # lights drawn on the boards
 'd41dac87','1b8c113a','3fcf6407','491d3b6e','58888274','eda4647f'} # its drums: GH2's drummer plays his own
# --- the yard's own files ---
def nodes(g):
    out=[]; root,=struct.unpack_from('<I',g,0x10)
    def go(o):
        while o!=0xffffffff:
            s=struct.unpack_from('<7f',g,o+0x10); w=struct.unpack_from('<13I',g,o+0x2c); out.append((o,s,w))
            if not w[0]&2 and w[1]!=0xffffffff: go(w[1])
            o=w[3]
    go(root); return out
def lists(g,a,end):
    """the batches one leaf sends to be drawn"""
    o=a+0x10; out=[]; regs={}; b={}
    while o+4<=end:
        w,=struct.unpack_from('<I',g,o); num=w>>16&255; c=w>>24&0x7f; o+=4
        if c&0x60==0x60:
            vn=(c>>2&3)+1; vl=c&3; size=((num or 256)*vn*(4,2,1)[vl]+3)&~3; d=g[o:o+size]; o+=size
            if vn==3 and vl==0:
                for lo,hi,r in np.frombuffer(d,'<u4').reshape(-1,3).tolist(): regs[r]=lo|hi<<32
            elif vn==2 and vl==0: b['uv']=d
            elif vn==4 and vl==2: b['rgba']=np.frombuffer(d,'u1').reshape(-1,4)
            elif vn==3 and vl==2: b['rgb']=d
            elif vn==4 and vl==1: b['pos']=np.frombuffer(d,'<i2').reshape(-1,4)
            elif vn==4 and vl==0 and not (num==1 and 'uv' not in b): b['big']=d
        elif c in(0x14,0x15,0x17):
            if 'uv' in b: b['regs']=dict(regs); out.append(b); b={}
        elif c==0x20: o+=4
        elif c in(0x30,0x31): o+=16
        elif c not in(0,1,2,3,4,5,6,7,0x10,0x11,0x13): break
    return out
def pictures(t,groups=15):
    base=struct.unpack_from('<I',t,12)[0]; O={}
    for gi in range(groups):
        w=struct.unpack_from('<20I',t,0x10+0x50*gi)
        for i in range(w[16],w[16]+w[15]):
            o=0x4c0+0x40*i; key=struct.unpack_from('<I',t,o)[0]; tx,=struct.unpack_from('<Q',t,o+16); pa,pz,ca,cz=struct.unpack_from('<4I',t,o+40); W,H=1<<(tx>>26&15),1<<(tx>>30&15); c=np.frombuffer(t,'u1',cz,base+ca)
            if tx>>51&15: q=c.view('<u2').astype(int); c=np.stack([(q&31)*255//31,(q>>5&31)*255//31,(q>>10&31)*255//31,(q>>15)*128],1).astype('u1')
            p=c.reshape(-1,4); b=t[base+pa:base+pa+pz]
            if tx>>20&63==0x14: im=p[neo.un4(b,W,H)]
            else:
                p=np.r_[p,np.zeros((max(0,256-len(p)),4),'u1')]; q=p.copy()
                for k in range(0,256,32): q[k+8:k+16],q[k+16:k+24]=p[k+16:k+24],p[k+8:k+16]
                im=q[neo.un8(np.frombuffer(b,'u1'),W,H)]
            O[gi,tx&0x3fff,tx>>37&0x3fff]=(f'{key:08x}',im)
    return O
def listed(d):
    """each thing of the yard's list by its name's sum: (place, turn, kind)"""
    out={}; q=qb.Q(d)
    def key(r,*names): return next((r[n] for n in names if n in r),None)
    N={f'{qb.crc(n):08x}':n for n in('Name','Pos','Angles','Class')}
    for t,_,v in q.items():
        if t==12 and isinstance(v,list) and v and isinstance(v[0],dict):
            for r in v:
                r={N.get(str(k).lstrip('#'),k):x for k,x in r.items()}; name=key(r,'Name','name'); pos=key(r,'Pos','pos')
                if name is None or pos is None: continue
                out[str(name).lstrip('$#')]=(np.array(pos,float),np.array(key(r,'Angles') or (0,0,0),float),str((r.get('flags') or ['']) [0]).lstrip('$#'),str(r.get('Class') or '').lstrip('$#'))
    return out
def turned(a):
    (sx,sy,sz),(cx,cy,cz)=np.sin(a),np.cos(a)
    return np.array([[1,0,0],[0,cx,sx],[0,-sx,cx]])@np.array([[cy,0,-sy],[0,1,0],[sy,0,cy]])@np.array([[cz,sz,0],[-sz,cz,0],[0,0,1]])
def scene(src):
    """[dict(obj, tex, im, p in metres, uv, c with 1 as it is, t, alpha)], each thing where it stands"""
    g=open(src+'/geom.bin','rb').read(); L=[q for q in nodes(g) if q[2][0]&2]; st=sorted({q[2][1]+0x10 for q in L})+[struct.unpack_from('<I',g,0x10)[0]]; T=pictures(open(src+'/tex.bin','rb').read()); P=listed(open(src+'/zone.qb','rb').read()); out=[]; level=f'{qb.crc("LevelObject"):08x}'
    for _,s,w in L:
        a=w[1]+0x10; obj=f'{w[5]:08x}'; at=P.get(obj)
        if obj in LEFT: continue
        for b in lists(g,a,st[st.index(a)+1]):
            m=len(b['uv'])//8; x=b['regs'].get(6,0); tex=T.get((w[4]-1,x&0x3fff,x>>37&0x3fff)); rg=b.get('rgba')
            if rg is None: rg=np.c_[np.frombuffer(b['rgb'],'u1',3*m).reshape(-1,3),np.full(m,128)] if 'rgb' in b else np.full((m,4),128)
            i=b['pos'].astype(int) if 'pos' in b else np.frombuffer(b['big'],'<i4').reshape(-1,4); p=i[:,:3]/4096.
            if len(p)!=m or np.abs(p).max()>200: continue # cards that turn to the camera
            p=p+np.array(s[:3]); f=i[:,3]; t=[(k-2,k-1,k) if not f[k]&0x20 else (k-1,k-2,k) for k in range(2,m) if not f[k]&0x8000]
            if at and (at[2] in MOVED or at[3] in('LevelObject',level)): p=p@turned(at[1])+at[0]
            out.append(dict(obj=obj,tex=tex[0] if tex else None,im=tex[1] if tex else None,p=p,uv=np.frombuffer(b['uv'],'<i4').reshape(-1,2)/4096.,c=rg[:m]/128.,t=np.array(t,int).reshape(-1,3),alpha=b['regs'].get(0x42,0)&0xff,clamp=b['regs'].get(8,0)&0xf))
    return out
def placed(p): return np.stack([p[...,0],-p[...,2],p[...,1]],-1)*INCH+OFF
# --- GH2's kinds of things ---
def texture(like,name,im):
    """256 colours with their clearness; the yard's pictures have no more"""
    h,w=im.shape[:2]; P,px=np.unique(im.reshape(-1,4),axis=0,return_inverse=True); assert len(P)<=256,(name,len(P))
    P=np.r_[P,np.zeros((256-len(P),4),'u1')]; Z=P.copy()
    for k in range(0,256,32): Z[k+8:k+16]=P[k+16:k+24]; Z[k+16:k+24]=P[k+8:k+16]
    r=milo.R(like); r.take(25); r.str(); tail=like[r.o:r.o+9]; r.o+=9; head=bytearray(like[r.o:r.o+32]); head[1]=8; struct.pack_into('<HHH',head,7,w,h,w)
    return like[:13]+struct.pack('<3I',w,h,8)+ps(name+'.png')+tail+bytes(head)+Z.tobytes()+px.astype('u1').tobytes()
def material(like,tex,blend,cut,clamp):
    """the picture times the light baked into the corners; blend 1 solid, 3 clear in part, 4 added"""
    i=like.index(b'.tex'); s=next(q for q in range(i,0,-1) if struct.unpack_from('<I',like,q-4)[0]==i+4-q); b=bytearray(like[:s-4]+ps(tex)+like[i+4:])
    b[13:17]=pu(blend); b[17:33]=struct.pack('<4f',1,1,1,1); b[33]=0; b[34]=1; b[35:39]=pu(1 if blend==1 else 2); b[39]=cut; b[45:49]=pu(0 if clamp else 1); return bytes(b)
def mesh(v,f,mat,own,parent,order):
    groups=[]; seen=set(); k=0; t=b''
    for q in f.tolist()+[None]: # as many corners at once as GH2's own rooms have
        if q is None or len(seen|set(q))>72 or k==54: groups.append(k); seen=set(); k=0
        if q: seen|=set(q); k+=1
    at=0
    for g in groups: t+=pu(g)+pu(3*g)+b''.join(pu(3*i) for i in range(1,g+1))+f[at:at+g].astype('<u2').tobytes(); at+=g
    c=(v[:,:3].min(0)+v[:,:3].max(0))/2; rad=float(np.linalg.norm(v[:,:3]-c,axis=1).max()); I=np.array([1,0,0,0,1,0,0,0,1,0,0,0],'<f4').tobytes()
    return (pu(28)+bytes(9)+pu(9)+I+I+pu(0)+ps('')+b'\0'+ps(parent)+pu(3)+b'\1'+struct.pack('<5f',*c,rad,order)+ps(mat)+ps(own)+pu(0)+pu(1)+b'\0'
        +pu(len(v))+v.astype('<f4').tobytes()+pu(len(f))+f.astype('<u2').tobytes()+pu(len(groups))+bytes(groups)+pu(0)+t)
def group(like,names):
    """like: a group's bytes; its things are others"""
    n=struct.unpack_from('<I',like,GROUP_AT)[0]; o=GROUP_AT+4
    for _ in range(n): o+=4+struct.unpack_from('<I',like,o)[0]
    return like[:GROUP_AT]+pu(len(names))+b''.join(ps(q) for q in names)+like[o:]
GROUP_AT=0; MOST=600 # triangles in one; GH2's own have up to 800
def built(S,out):
    """small1's room, with the yard in place of all that is seen"""
    global GROUP_AT
    x=opened(gh2.read(f'world/{LIKE}/og/gen/{LIKE}_geom.milo_ps2',own=True)); by={n:b for (_,n),b in zip(x.entries,x.bodies)}; kind={n:k for k,n in x.entries}
    b=by[LIKE+'_geom.grp']; GROUP_AT=b.index(pu(3)+ps('stage_web.grp'))
    parent=x.name; K=collections.defaultdict(list)
    for m in S:
        if m['im'] is None or not len(m['t']): continue
        blend={0x44:3,0x48:4}.get(m['alpha'],1); solid=m['im'][...,3].min()>=100
        if blend==3 and solid and m['c'][:,3].min()>.99: blend=1
        K[m['tex'],blend,int(blend==1 and not solid),int(m['clamp']&5==5)].append(m)
    d=milo.Dir(); d.version=x.version; d.cls,d.name,d.hash,d.root=x.cls,x.name,x.hash,x.root; d.entries=[]; d.bodies=[]; put=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(b))
    tex=next(b for (c,n),b in zip(x.entries,x.bodies) if c=='Tex' and n=='fridge.tex'); mat=by['fridge.mat']; had=set(); draw=[]; tris=0
    for (t,blend,cut,clamp),L in sorted(K.items(),key=lambda q:(q[0][1]!=1,q[0][2],q[0][1],q[0][0])):
        top=max(float(np.percentile(m['c'][:,:3],99)) for m in L); BRIGHT[t]=max(BRIGHT.get(t,1.),min(2.,top)) # corners brighter than the picture: it takes that, as a corner here cannot
        if t not in had: had.add(t)
        mn=f'{t}_{"solid" if blend==1 and not cut else "cut" if cut else "clear" if blend==3 else "glow"}{"_edge" if clamp else ""}.mat'
        draw.append((mn,t,blend,cut,clamp,L))
    for t in sorted(had):
        im=next(m['im'] for m in S if m['tex']==t).astype(float).copy(); im[...,:3]=(im[...,:3]*BRIGHT[t]).clip(0,255); put('Tex',t+'.tex',texture(tex,t,im.round().astype('u1')))
    names=[]
    for mn,t,blend,cut,clamp,L in draw:
        put('Mat',mn,material(mat,t+'.tex',blend,cut,clamp)); cells=collections.defaultdict(list)
        for m in L:
            c=placed(m['p']).mean(0); cells[tuple(np.floor(c[:2]/700).astype(int)) if blend==1 else 0].append(m)
        for k,q in sorted(cells.items(),key=lambda z:str(z[0])):
            V=[];F=[];o=0
            for m in q:
                p=placed(m['p']); a=p[m['t']]; fn=np.cross(a[:,1]-a[:,0],a[:,2]-a[:,0]); n=np.zeros_like(p)
                for j in range(3): np.add.at(n,m['t'][:,j],fn)
                n/=np.maximum(np.linalg.norm(n,axis=1),1e-9)[:,None]; c=np.c_[(m['c'][:,:3]/BRIGHT[t]).clip(0,1),m['c'][:,3].clip(0,1)]
                V.append(np.c_[p,n,c,m['uv']]); F.append(m['t']+o); o+=len(p)
            V=np.concatenate(V); F=np.concatenate(F); w,iv=np.unique(V.round(4),axis=0,return_inverse=True); F=iv.reshape(-1)[F]; F=F[(F[:,0]!=F[:,1])&(F[:,1]!=F[:,2])&(F[:,0]!=F[:,2])]
            for a in range(0,len(F),MOST):
                f=F[a:a+MOST]; u,i=np.unique(f,return_inverse=True); n=f'yard.{len(names)}.mesh'; names.append(n); put('Mesh',n,mesh(w[u],i.reshape(-1,3),mn,n,parent,0.)); tris+=len(f)
    kept={'stage.env','bar.env','stage_web.env','STAGE_omni.lit','bar01.lit','STAGE_back_wall_flood.lit','op_stagelight01.tex','default.cam'}
    for (c,n),b in zip(x.entries,x.bodies):
        if n in kept: put(c,n,b)
    for n in('amps_left_guitar.grp','amps_right_bass.grp','amps_left_bass.grp','amps_right_guitar.grp'): put('Group',n,group(by[LIKE+'_geom.grp'],[]))
    put('Group',LIKE+'_geom.grp',group(by[LIKE+'_geom.grp'],names))
    b=milo.write(d); open(out,'wb').write(b); print('yard',len(b)>>10,'KB',len(names),'meshes',tris,'triangles',len(had),'pictures; brightened',round(max(BRIGHT.values()),2))
BRIGHT={}
# --- who stands where ---
def solid(S):
    T=np.concatenate([placed(m['p'])[m['t']] for m in S if m['alpha'] not in(0x44,0x48) and np.abs(m['p']).max()<45]); return T
def ground(T,x,y,top=1e9):
    """the height of the highest thing at a place that is not above top, or None"""
    a,b,c=T[:,0],T[:,1],T[:,2]; d=(b[:,0]-a[:,0])*(c[:,1]-a[:,1])-(c[:,0]-a[:,0])*(b[:,1]-a[:,1]); ok=np.abs(d)>1e-6; d=np.where(ok,d,1)
    u=((x-a[:,0])*(c[:,1]-a[:,1])-(c[:,0]-a[:,0])*(y-a[:,1]))/d; v=((b[:,0]-a[:,0])*(y-a[:,1])-(x-a[:,0])*(b[:,1]-a[:,1]))/d; z=a[:,2]+u*(b[:,2]-a[:,2])+v*(c[:,2]-a[:,2]); k=ok&(u>=0)&(v>=0)&(u+v<=1)&(z<=top)
    return float(z[k].max()) if k.any() else None
LAWN=-3.3*INCH; STANDS={'start_drummer.way':(-8.,108.)} # small1's drummer is further to one side than the rug is
def crowded(b,T):
    """the crowd's record with everyone on the lawn, none where something stands"""
    r=milo.R(b); r.o=b.index(ps('crowd_area.mesh'))+4+15; r.u32(); r.u8(); kinds=r.u32()
    for _ in range(kinds): r.str(); r.f(3)
    head=b[:r.o]; many=[]
    for _ in range(kinds): many.append(r.u32()); r.take(48*many[-1])
    rng=np.random.default_rng(3); spots=[]; near=T[(T[...,1].min(1)<-60)&(T[...,1].max(1)>-740)&(T[...,0].min(1)<320)&(T[...,0].max(1)>-320)]
    for _ in range(4000):
        x,y=rng.uniform(-270,222),rng.uniform(-660,-95)
        if any((x-a)**2+(y-c)**2<31**2 for a,c,_ in spots): continue
        z=[ground(near,x+i,y+j,LAWN+80) for i in(-9,9) for j in(-9,9)]
        if None in z or max(z)-min(z)>7 or abs(np.mean(z)-LAWN)>16: continue
        spots.append((x,y,float(np.mean(z))))
        if len(spots)==sum(many): break
    print('crowd',len(spots),'of',sum(many)); order=rng.permutation(len(spots)); out=b''; at=0
    for m in many:
        q=order[at:at+m]; at+=m; out+=pu(len(q))+b''.join(np.array([1,0,0,0,1,0,0,0,1,spots[j][0],spots[j][1],spots[j][2]+47.5],'<f4').tobytes() for j in q)
    return head+out+b[r.o:]
def people(T,out):
    """small1's band and crowd, each on what is under them here"""
    x=opened(gh2.read(f'world/{LIKE}/gen/{LIKE}_chars.milo_ps2',own=True))
    for j,((c,n),b) in enumerate(zip(x.entries,x.bodies)):
        if c=='Waypoint':
            b=bytearray(b); was=struct.unpack_from('<3f',b,126); px,py=STANDS.get(n,was[:2]); pz=was[2]; z=[ground(T,px+i,py+k,45) for i in(-8,0,8) for k in(-8,0,8)]; assert None not in z,n; z=float(np.median(z))
            print(' ',n,(round(px),round(py)),'from',round(pz,1),'to',round(z,1))
            b=bytes(b).replace(struct.pack('<3f',*was),struct.pack('<3f',px,py,z)); x.bodies[j]=b
        if c=='WorldCrowd': x.bodies[j]=crowded(b,T)
        if n=='crowd_area.mesh':
            m=m28.read(b); i=b.index(m.verts.astype('<f4').tobytes()); v=m.verts.copy(); w=m.world[9:]; v[:,2]=LAWN; lo,hi=v[:,:2].min(0),v[:,:2].max(0); v[:,0]=(v[:,0]-lo[0])/(hi[0]-lo[0])*480-265-w[0]; v[:,1]=(v[:,1]-lo[1])/(hi[1]-lo[1])*560-655-w[1]; x.bodies[j]=b[:i]+v.astype('<f4').tobytes()+b[i+len(v)*48:]
    open(out,'wb').write(milo.write(x))
def stood(b):
    """a camera behind the yard's back wall comes before it; one under the front of the deck, above it"""
    b=bytearray(b); o=0; moved=0
    while o+48<=len(b):
        m=np.frombuffer(bytes(b[o:o+48]),'<f4')
        if np.isfinite(m).all() and abs(m[:9]).max()<1.05 and abs(m[:9].reshape(3,3)@m[:9].reshape(3,3).T-np.eye(3)).max()<2e-3 and 1<abs(m[9:]).max()<1e4:
            x,y,z=m[9:]; w=(x,min(y,118.),z if z>-20 or y<-110 else 14.)
            if w!=(x,y,z) and abs(x)<160 and y<200: struct.pack_into('<3f',b,o+36,*w); moved+=1
            o+=48
        else: o+=1
    return bytes(b),moved
def shots(which,out):
    """the cameras are small1's; what they leave out of sight in its room is not here"""
    x=opened(gh2.read(f'world/{LIKE}/gen/{LIKE}{which}.milo_ps2',own=True)); g=opened(gh2.read(f'world/{LIKE}/og/gen/{LIKE}_geom.milo_ps2',own=True)); gone={n for c,n in g.entries if c=='Mesh'}; cut=moved=0
    for j,((c,n),b) in enumerate(zip(x.entries,x.bodies)):
        if c!='CamShot': continue
        o=0
        while o+8<len(b):
            k,=struct.unpack_from('<I',b,o); p=o+4; names=[]
            for _ in range(k if 0<k<64 else 0):
                if p+4>len(b): break
                l,=struct.unpack_from('<I',b,p)
                if not 0<l<64 or p+4+l>len(b) or min(b[p+4:p+4+l])<32: break
                names.append(b[p+4:p+4+l].decode('latin1')); p+=4+l
            if names and len(names)==k and gone&set(names): left=[q for q in names if q not in gone]; cut+=k-len(left); b=b[:o]+pu(len(left))+b''.join(map(ps,left))+b[p:]
            o+=1
        for q in gone: assert ps(q) not in b,(n,q)
        x.bodies[j],k=stood(b); moved+=k
    assert x.root.count(ps(LIKE))==1,x.root.count(ps(LIKE)); x.root=x.root.replace(ps(LIKE),ps(TOKEN)); open(out,'wb').write(milo.write(x)); print('shots',which or 'one player',len(x.entries),'; names taken out',cut,'; cameras moved',moved)
def written(root):
    """a script in GH2's own form"""
    def node(q):
        k,v=q
        if k in(0x10,0x11,0x13): return pu(k)+struct.pack('<HI',len(v),0)+b''.join(map(node,v))
        if k==0: return pu(k)+struct.pack('<i',v)
        if k==1: return pu(k)+struct.pack('<f',v)
        return pu(k)+(pu(0) if v is None else ps(v))
    plain=b'\1'+node(root)[4:]; return pu(1)+inventory.rand_stream(pu(1)+plain)
def script(out):
    _,root,_=inventory.decode_dtb(gh2.read(f'world/{LIKE}/gen/{LIKE}.dtb',own=True))
    def own(q): k,v=q; return (k,[own(c) for c in v]) if k in(0x10,0x11,0x13) else (k,{LIKE:TOKEN,LIKE+'_bank':TOKEN+'_bank'}.get(v,v)) if k==5 else q
    first=next(q for q in root[1] if q[0]==0x10 and q[1][0]==(5,'WorldDir')); b=written((0x10,[own(first)])); open(out,'wb').write(b); print(inventory.render_root(inventory.decode_dtb(b)[1])[:160])
def lights(out):
    """small1's lighting without its lamps: they hang off a ceiling the yard has not"""
    x=opened(gh2.read(f'world/{LIKE}/og/gen/{LIKE}_lighting.milo_ps2',own=True)); N=[n for _,n in x.entries]; n='light_can_frt_06_target.mesh'; b=x.bodies[N.index(n)]; bare=b[b.rindex(ps(n))+len(ps(n)):]
    for n in('master_cannon.mesh','flare_can.mesh'): i=N.index(n); b=x.bodies[i]; x.bodies[i]=b[:b.rindex(ps(n))+len(ps(n))]+bare; assert not len(m28.read(x.bodies[i]).faces)
    for i,(c,_) in enumerate(x.entries): # nor their glass, which GH2's flares have none of either
        if c=='Spotlight': x.bodies[i]=x.bodies[i].replace(ps('spot_lens.mat'),ps(''))
    open(out,'wb').write(milo.write(x))
def photos(path,out):
    import venue_photos as v; from PIL import Image
    im=Image.open(path).convert('RGB'); w,h=im.size; cut=round((w-h*140/92)/2); cut=max(cut,0)
    open(out+'/photo.bmp','wb').write(v.whole(im.resize((512,256),Image.LANCZOS))); open(out+'/photo_small.bmp','wb').write(v.texture(im.crop((cut,0,w-cut,h)).resize((128,128),Image.LANCZOS)))
if __name__=='__main__':
    src,out,photo=sys.argv[1:]; os.makedirs(out,exist_ok=True); photos(photo,out); S=scene(src); T=solid(S); print(len(S),'pieces',len(T),'solid triangles')
    built(S,out+'/room.milo'); people(T,out+'/people.milo'); script(out+'/venue.dtb'); lights(out+'/lights.milo')
    for k,n in(('','shots'),('_mp','shots_versus'),('_coop','shots_coop')): shots(k,f'{out}/{n}.milo')
