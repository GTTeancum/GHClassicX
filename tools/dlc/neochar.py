"""World Tour's and Metallica's Clive, Metallica's Casey and Band Hero's Midori as GH2 characters, each on a skeleton of their own size,
moving as GH2's own do ("base_character" in the pack). Who wears what is in neo.py; how a body is fitted is gh3char.py's.
neochar.py [clivewt] [clivem] [caseym] [midoribh]: model.milo and menu.milo of an outfit in the pack gh4, its highway and photos."""
import os,sys,struct,heapq,numpy as np
import neo,gh2,milo,rig,midori as mi,gh3char as g3
from milo import ps,pu
from characters.opened import opened
from PIL import Image,ImageOps
from scipy.ndimage import distance_transform_edt
T=mi.T; ID='gh4'; A,S,F=mi.A,mi.S,g3.F; MOST=8000 # triangles
WHO={'clivewt':'classic','clivem':'classic','caseym':'rock1','midoribh':'alterna1','midoripet':'alterna1','midoricap':'alterna1','judybh':'alterna1'}
BH={'midoribh','midoripet','midoricap','judybh'} # Band Hero's, each all of one piece
SKIN={'clivewt':(0x8b42b644,0x92be3f28,0xfc4586d2,0x020122b9,0x7506122f),'caseym':(0xad3fcadf,0xa48986fa,0xd38eb66c,0x4331abfd,0x34369b6b),'midoribh':(0xcc6715ca,0x9c557477),'midoripet':(0x8c4839e5,0x708270d8),'midoricap':(0x434e901b,0xbf84d926),'judybh':(0x6c85e82a,0x37c24f66)}; SKIN['clivem']=SKIN['clivewt']
SKIN.update(axel2=(0x5b87918b,0xac5b3f74),axel4=(0xec3b365f,0x60a22d24),casey4=(0x2cca8b67,0x483bca4e,0xd000c25a,0xac5b3f74),casey5=(0xe0807063,0x978740f5,0x703f6df2),clive1=(0xd09318c2,0x9b942876),clive3=(0xdcef256a,0x97e815de),
 eddie3=(0x60a22d24,0xe0339937),izzy2=(0x28c37e6d,0x7e192e77,0x54988343),izzy4=(0xfe9a9d70,0x1dc91b4d,0x82c1605e,0xb59dadc4),johnny5=(0xa66bc365,0xdfb77bc1,0x3f6292df),lars1=(0x5b87918b,0xac5b3f74),lars2=(0x031058eb,0xac5b3f74),
 pandora2=(0x740336e3,0x74454018,0x0858cbcd),pandora3=(0xbf5fe546,0xd2324bac,0xc3041868),pandora4=(0xa25ad5fe,0x17957522,0xde0128d0))
MORE={f'{n}{k}' for n,k in neo.QUEUE}; BH|=MORE; _base=dict(axel='metal1',casey='rock1',clive='classic',eddie='rockabill1',izzy='glam1',johnny='punk1',lars='deathmetal1',pandora='goth2'); WHO.update({f'{n}{k}':_base[n] for n,k in neo.QUEUE})
def sorted_out(who,ms):
    """which of the queue's parts are of the head, which its hair, which stay as fine as they are: by the bones they hang on"""
    global HEADMAT,FRINGE,FINE
    if who not in MORE: return
    N=mi.NAME; face=np.array([any(k in x for k in('Jaw','Lip','lid','Brow','Eye','Cheek','Mouth','Nose','Tongue')) for x in N]); head=np.array(['Head' in x for x in N]); H=set(SKIN[who]); R=set(); K=set()
    for m in ms:
        w=m['w']; f=(w*face[m['b']]).sum()/w.sum(); h=(w*head[m['b']]).sum()/w.sum(); m['up']=(w*(face|head)[m['b']]).sum(1)>.3
        if f+h>=.35: H.add(m['mat'])
        if f+h>=.35 and f<.15 and m['mat'] not in SKIN[who]: R.add(m['mat'])
        if f>=.3 or m['mat'] in R or len(m['t'])<130: K.add(m['mat'])
    if who=='lars2': K|={0x3663a299,0x5b87918b} # rings, buckles and spikes: their holes close with fewer
    HEADMAT,FRINGE,FINE=H,R,K
FINE=()
HEAD=('head','hair','fhair','glasses') # parts on the first picture; the rest on the second
HEADMAT=(0xcc6715ca,0x9c557477,0x77f2365c,0xee112c22,0xba0ff5a4,0x54f1b5b5,0x4c1f63d3, # Band Hero's are all one part: hands, hair, hat and face
 0x8c4839e5,0xae3e000d,0xe10b1127,0xebf2cc5f,0xc11a71eb,0x180fe5de,0x9f70413c, 0x434e901b,0x6138a9f3,0xbbc1c895,0xb84790c4,0x3a68a38e,0xf8dbb38d,0xda1b8876, 0x6c85e82a,0xf47af7f7,0x828b8906,0xf2e17d89,0x6a1e6254,0x12349497,0x6533a401,0xf58cb990)
FRINGE=(0x77f2365c,0x180fe5de,0x9f70413c,0xf8dbb38d,0xda1b8876,0x6533a401,0xf58cb990)
# hair's own colours, as their photos on the disc have them: the dots are grey
INK={(w,m):c for w,l in {'clivewt':((0xfe712f66,(66,54,44)),(0x0bf83fe3,(66,54,44)),(0x25e1c15f,(70,48,34))),'clivem':((0xfe712f66,(66,54,44)),(0x0bf83fe3,(66,54,44)),(0x25e1c15f,(86,40,22))),'caseym':((0x6bc41929,(290,215,125)),)}.items() for m,c in l}
INK.update({(w,0x5ca1b):(22,18,14) for w in('clivewt','clivem')})
def tables(who):
    """midori.py's tables, for this one"""
    mi.HAIR=False; mi.REST=neo.skeleton(who); mi.NAME=mi.REST[0]; mi.IX.clear(); mi.IX.update({n:i for i,n in enumerate(mi.NAME)}); mi.BIND=[mi.world(np.linalg.inv(m)[:,:3]) for m in mi.REST[4]]
    P={'pelvis':'Pelvis','spine1':'Stomach_Lower','spine2':'Stomach_Upper','spine3':'Chest','neck':'Neck','head':'Head'}
    for s in 'LR':
        P.update({f'{s}-clavicle':f'Collar_{s}',f'{s}-upperArm':f'Bicep_{s}',f'{s}-foreArm':f'Forearm_{s}',f'{s}-hand':f'Palm_{s}',f'{s}-thigh':f'Thigh_{s}',f'{s}-knee':f'Knee_{s}',f'{s}-ankle':f'Ankle_{s}'})
        for a,b in zip(g3.FINGERS,('Thumb','Index','Middle','Ring','Pinkey')):
            for i,q in enumerate(('Base','Mid','Top')):
                if f'Bone_Hand_{b}_{q}_{s}' in mi.IX: P[f'{s}-{a}{i+1:02}']=f'Hand_{b}_{q}_{s}'
    mi.PAIR.clear(); mi.PAIR.update({F(a):mi.IX['Bone_'+b] for a,b in P.items()})
# --- what is never seen ---
def covered(p,n,C):
    """whether a surface of C stands over each point: from a little under it to a hand's breadth off"""
    a,b,c,uv,tex=C; o=p-n*.03; e1,e2=b-a,c-a; out=np.zeros(len(p),bool)
    for k in range(len(p)):
        h=np.cross(n[k],e2); d=(e1*h).sum(1); ok=abs(d)>1e-12; f=np.where(ok,1/np.where(ok,d,1),0); s=o[k]-a; u=f*(s*h).sum(1); q=np.cross(s,e1); v=f*(q@n[k]); t=f*(e2*q).sum(1)
        for j in np.flatnonzero(ok&(u>=-.02)&(v>=-.02)&(u+v<=1.02)&(t>0)&(t<.08)):
            x=uv[j,0]*(1-u[j]-v[j])+uv[j,1]*u[j]+uv[j,2]*v[j]; hh,w=tex[j].shape[:2]
            if tex[j][int(np.floor(x[1]*hh))%hh,int(np.floor(x[0]*w))%w,3]>=64: out[k]=True; break
    return out
def bare(who,ms):
    """without the skin that is under the clothes: the discs' games hide it, and it comes through the cloth when it bends"""
    over=[m for m in ms if m['mat'] not in SKIN[who] and not(who not in BH and 'head' in m['part'])]
    C=[np.concatenate([m['p'][m['t'][:,k]] for m in over]) for k in range(3)]+[np.concatenate([m['uv'][m['t']] for m in over]),[m['tex'] for m in over for _ in m['t']]]; gone=0
    for m in ms:
        if m['mat'] not in SKIN[who]: continue
        t=m['t']; cov=~m['up'][t].any(1) if 'up' in m else np.ones(len(t),bool) # a face stays whole
        for a in ((.9,.05,.05),(.05,.9,.05),(.05,.05,.9),(.48,.48,.04),(.04,.48,.48),(.48,.04,.48),(1/3,1/3,1/3)): i=np.flatnonzero(cov); cov[i]=covered(np.einsum('k,tkd->td',a,m['p'][t[i]]),np.einsum('k,tkd->td',a,m['n'][t[i]]),C)
        m['t']=t[~cov]; gone+=int(cov.sum())
    print('  skin under the clothes, left out:',gone,'triangles'); return [m for m in ms if len(m['t'])]
def under(who,ms):
    """what is left of the skin at the edges of the clothes, a little further in: with fewer triangles the two cross"""
    over=[m for m in ms if m['mat'] not in SKIN[who] and m['mat'] not in HEADMAT]; C=[np.concatenate([m['p'][m['t'][:,k]] for m in over]) for k in range(3)]+[np.concatenate([m['uv'][m['t']]%1 for m in over]),[m['tex'] for m in over for _ in m['t']]]; k=0
    for m in ms:
        if m['mat'] in SKIN[who]: c=covered(m['p'],m['n'],C)&~m.get('up',np.zeros(len(m['p']),bool)); m['p']=m['p']-m['n']*(c[:,None]*.012); k+=int(c.sum())
    print('  skin moved in under the clothes:',k,'points')
# --- fewer triangles ---
def thin(m,most,small=False):
    """points taken into a neighbour, the flattest places first; the edges of a mesh and of its picture stay"""
    p,t=m['p']*1000,[list(map(int,q)) for q in m['t']]; n=len(p); at={}
    key=[tuple(q) for q in np.round(p,2)]; same={}
    for i in {i for q in t for i in q}: same[key[i]]=same.get(key[i],0)+1
    Q=np.zeros((n,4,4)); near=[set() for _ in range(n)]; ed={}
    for k,q in enumerate(t):
        c=np.cross(p[q[1]]-p[q[0]],p[q[2]]-p[q[0]]); z=np.linalg.norm(c)
        if z>1e-9: v=np.r_[c/z,-(c/z)@p[q[0]]]; K=np.outer(v,v)*z/2
        else: K=0
        for i in range(3): Q[q[i]]+=K; near[q[i]].add(k); e=tuple(sorted((q[i],q[i-1]))); ed[e]=ed.get(e,0)+1
    if small: # a ring or a buckle counts by its own size, or its hole closes first
        up=list(range(n)); first={}
        def root(i):
            while up[i]!=i: up[i]=up[up[i]]; i=up[i]
            return i
        for i in range(n): up[root(i)]=root(first.setdefault(key[i],i))
        for q in t: up[root(q[1])]=root(q[0]); up[root(q[2])]=root(q[0])
        g=np.array([root(i) for i in range(n)])
        for c in np.unique(g): i=np.flatnonzero(g==c); Q[i]*=np.clip(400/max(np.linalg.norm(np.ptp(p[i],axis=0)),1),1,12)**2
    fixed=np.array([same.get(key[i],0)>1 for i in range(n)])
    for (a,b),c in ed.items():
        if c!=2: fixed[a]=fixed[b]=True
    W=[{b:w for b,w in zip(m['b'][i],m['w'][i]) if w>0} for i in range(n)]; stamp=[0]*n; live=len(t); H=[]
    def cost(a,b): v=np.r_[p[b],1]; return float(v@(Q[a]+Q[b])@v)+40*sum(abs(W[a].get(k,0)-W[b].get(k,0)) for k in {*W[a],*W[b]})*np.linalg.norm(p[a]-p[b])+.02*((p[a]-p[b])**2).sum()
    def push(a):
        if fixed[a]: return
        for b in {i for k in near[a] for i in t[k]}-{a}: heapq.heappush(H,(cost(a,b),a,b,stamp[a],stamp[b]))
    for a in range(n): push(a)
    while live>most and H:
        _,a,b,x,y=heapq.heappop(H)
        if stamp[a]!=x or stamp[b]!=y: continue
        keep=[k for k in near[a] if b not in t[k]]; drop=[k for k in near[a] if b in t[k]]; ok=len(drop)==2
        for k in keep:
            q=t[k]; r=[b if i==a else i for i in q]; c0=np.cross(p[q[1]]-p[q[0]],p[q[2]]-p[q[0]]); c1=np.cross(p[r[1]]-p[r[0]],p[r[2]]-p[r[0]]); z=np.linalg.norm(c0)*np.linalg.norm(c1)
            if z<1e-9 or c0@c1<.5*z: ok=False; break
        if not ok: continue
        for k in drop:
            for i in t[k]: near[i].discard(k)
        for k in keep: t[k]=[b if i==a else i for i in t[k]]; near[b].add(k)
        for k in drop: t[k]=None
        live-=2; near[a]=set(); stamp[a]+=1; Q[b]+=Q[a]; stamp[b]+=1; push(b)
        for i in {i for k in near[b] for i in t[k]}-{b}:
            if not fixed[i]: heapq.heappush(H,(cost(i,b),i,b,stamp[i],stamp[b]))
    m['t']=np.array([q for q in t if q])
def thinned(who,ms):
    total=sum(len(m['t']) for m in ms); full=[len(m['t']) for m in ms]
    if total<=MOST: return ms
    small=[] # how closely packed each mesh is: what is finest gives the most
    for m in ms: p=m['p'][m['t']]; small.append(np.linalg.norm(np.cross(p[:,1]-p[:,0],p[:,2]-p[:,0]),axis=1).sum()/2)
    face=[m['mat'] in(0xee112c22,0xda38fa47,0x77f2365c,0xba0ff5a4,0xae3e000d,0xebf2cc5f,0x6138a9f3,0xb84790c4,0xf47af7f7,0xf2e17d89,0x6a1e6254,0xaf0a1413,0x5891f135,0xd80d2485,0x3fb50982,0x025b2887) for m in ms] if who not in MORE else [m['mat'] in FINE for m in ms]; lo,hi=0.,1e9
    for _ in range(60):
        k=(lo+hi)/2; n=[f if q else min(f,max(f*.45,k*a**.5)) for f,a,q in zip(full,small,face)]
        if sum(n)>MOST: hi=k
        else: lo=k
    for m,n,f in zip(ms,n,full):
        if n<f-1: thin(m,int(n),who in MORE)
    print('  triangles',total,'->',sum(len(m['t']) for m in ms),{f"{m['mat']:08x}":(f,len(m['t'])) for m,f in zip(ms,full) if f>len(m['t'])}); return ms
# --- pictures ---
def colour(who,m):
    """its dots as the game would tint them: a colour over 128, so much as leaves its light end short of white"""
    c=m['tex'][...,:3].astype(float); i=INK.get((who,m['mat']))
    if i: c=c*np.array(i)/150.
    elif m['tint']: c=c*np.array(m['tint'])/max(170,max(m['tint']))
    a=m['tex'][...,3]>=(16 if 'glasses' in m['part'] else 64); return np.dstack([c.clip(0,255),a*255.])
def pack(L,W,H):
    """corners of boxes set in rows, the tallest first; None when they do not all go in"""
    at={}; x=y=row=0
    for i in sorted(range(len(L)),key=lambda i:(-L[i][1],-L[i][0])):
        w,h=L[i]
        if x+w>W: x=0; y+=row; row=0
        if w>W or y+h>H: return None
        at[i]=(x,y); x+=w; row=max(row,h)
    return at
def atlas(who,ms):
    """each picture's part that is used, side by side on one; the meshes' uv follow. (dots, whether there, the meshes)"""
    G={}
    for m in ms: # a coordinate goes round at 16: the corners of one triangle are never that far apart
        u=m['uv'][m['t']]; u=u[:,:1]+(u-u[:,:1]+8)%16-8; u=u-np.floor(u.min(1,keepdims=True)+1e-3); m['tu']=u; G.setdefault((m['key'],m['tint'],INK.get((who,m['mat'])),'glasses' in m['part']),[]).append(m)
    box=[]
    for L in G.values():
        h,w=L[0]['tex'].shape[:2]; q=np.concatenate([m['tu'].reshape(-1,2) for m in L])*[w,h]; a=np.floor(q.min(0)).astype(int)-2; b=np.ceil(q.max(0)).astype(int)+2; c=colour(who,L[0]); box.append([c[np.arange(a[1],b[1])[:,None]%h,np.arange(a[0],b[0])%w],a,w,h,1.])
    while True:
        size=[(int(np.ceil(b[0].shape[1]*b[4])),int(np.ceil(b[0].shape[0]*b[4]))) for b in box]
        for W,H in((256,256),(512,256),(512,512)):
            at=pack(size,W,H)
            if at: break
        if at: break
        i=max(range(len(box)),key=lambda i:size[i][0]*size[i][1]*(1 if min(size[i])>40 else 0)); box[i][4]*=.9
    O=np.zeros((H,W,4)); O[...,:3]=40
    for i,(L,(c,a,w,h,k)) in enumerate(zip(G.values(),box)):
        x,y=at[i]; sw,sh=size[i]; fx,fy=sw/c.shape[1],sh/c.shape[0]
        if k<1: c=np.dstack([np.asarray(Image.fromarray(c[...,j].astype('f4')).resize((sw,sh),Image.LANCZOS)) for j in range(4)]).clip(0,255)
        O[y:y+sh,x:x+sw]=c
        for m in L: m['tu']=((m['tu']*[w,h]-a)*[fx,fy]+[x,y])/[W,H]
    print('  picture',(W,H),'of',len(box),'parts; made smaller:',[round(b[4],2) for b in box if b[4]<1]); return O,ms
def inked(O):
    """(256 colours in order, dots): what is there solid, what is not in the colour of what it is beside"""
    there=O[...,3]>127; c=O[...,:3].round().astype('u1'); n=0 if there.all() else 24
    if n: at=distance_transform_edt(~there,return_distances=False,return_indices=True); c=c[tuple(at)]
    def few(q,k): im=Image.fromarray(q[None]).quantize(k,method=Image.Quantize.MEDIANCUT,kmeans=3,dither=Image.Dither.NONE); p=np.array((im.getpalette()+[0]*768)[:3*k],'u1').reshape(-1,3); return p,np.array(im)[0]
    P=np.zeros((256,4),'u1'); px=np.zeros(there.shape,'u1'); p,i=few(c[there],256-n); P[:len(p),:3]=p; P[:256-n,3]=128; px[there]=i
    if n: p,i=few(c[~there],n); P[256-n:256-n+len(p),:3]=p; px[~there]=i+256-n
    return P,px
def texture(like,name,P,px):
    Z=P.copy(); h,w=px.shape
    for k in range(0,256,32): Z[k+8:k+16]=P[k+16:k+24]; Z[k+16:k+24]=P[k+8:k+16]
    r=milo.R(like); r.take(25); r.str(); tail=like[r.o:r.o+9]; r.o+=9; head=bytearray(like[r.o:r.o+32]); head[1]=8; struct.pack_into('<HHH',head,7,w,h,w)
    return like[:13]+struct.pack('<3I',w,h,8)+ps(name+'.png')+tail+bytes(head)+Z.tobytes()+px.tobytes()
# --- the body ---
def scalp(who,ms):
    """Clive's parting is open to the top of his head: that much of his head is as dark as his hair"""
    if 'clive' not in who: return
    top=mi.REST[4][mi.IX['Bone_Head']]; h=np.linalg.inv(top)[3,1]
    for m in list(ms):
        if m['mat']!=0x85993e76: continue
        c=m['p'][m['t']].mean(1)[:,1]>h+SCALP; ms.append(dict(m,mat=0x5ca1b,t=m['t'][c])); m['t']=m['t'][~c]; print('  scalp',int(c.sum()),'triangles')
SCALP=.155
def stood(ms):
    """with the soles on the floor: World Tour's stand theirs by the moves"""
    d=-min(m['p'][:,1].min() for m in ms); print('  raised',round(d*S,2),'inches')
    for m in ms: m['p']=m['p']+[0,d,0]
    for b in mi.BIND: b[3,2]+=d*S
def lids(who,ms):
    """Metallica's faces have one bone for an eye and both its lids: what is over the middle of Casey's goes to GH2's upper lids"""
    X=mi.IX
    if who in BH: # her fringe hangs on her lids and brows: it stays with her head
        for m in ms:
            if m['mat'] in FRINGE: m['b']=np.where(np.isin(m['b'],[i for n,i in X.items() if 'lid' in n or 'Brow' in n]),X['Bone_Head'],m['b'])
    if who!='caseym': return
    for s,b in(('L','c3debd8f'),('R','39d180ec')):
        i=X[b]; c=np.linalg.inv(mi.REST[4][i])[3,:3]; j=len(mi.NAME)+(s=='R')
        for m in ms:
            if m['mat'] not in(0xda38fa47,0xced973e1): continue
            y=(m['p'][:,1]-c[1])*1000; z=(m['p'][:,2]-c[2])*1000; up=(y>1.5)&(z>6)
            m['b']=np.where((m['b']==i)&up[:,None],j,m['b'])
def dressed(who):
    """[(page, meshes)], once: what both of its files are made of"""
    tables(who); _,ms=neo.person(who); sorted_out(who,ms); ms=thinned(who,bare(who,ms)); under(who,ms) if who in BH-{'midoribh'} else None; lids(who,ms); scalp(who,ms); stood(ms); first=lambda m:m['mat'] in HEADMAT if who in BH else any(k in m['part'].split('_') for k in HEAD) and 'acc' not in m['part']
    out=[]
    for k in(1,0):
        O,L=atlas(who,[m for m in ms if first(m)==bool(k)]); P,px=inked(O); Image.fromarray(np.dstack([P[px][...,:3],P[px][...,3].astype(int).clip(0,127).astype('u1')*2])).save(T+f'neo_{who}_{k}.png'); out.append(('ba'[k],P,px,L))
    return out
def posed(page,M):
    """its meshes stood as the donor stands, split by whether their picture has clear dots: [(cut, mesh for midori.pieces)]"""
    _,P,px,L=page; clear=P[px][...,3]<64; H,W=px.shape; b=np.array([(i,j,7-i-j) for i in range(8) for j in range(8-i)])/7.; out=[]
    for m in L:
        t=m['t']; at=np.einsum('kc,tcd->tkd',b,m['tu']); cut=clear[(at[...,1]*H).astype(int).clip(0,H-1),(at[...,0]*W).astype(int).clip(0,W-1)].any(1); p=m['p']@A*S; n=m['n']@A; Q=np.zeros_like(p); N=np.zeros_like(n)
        for i in np.unique(m['b'][m['w']>0]):
            _,R,s=M[i]; w=(m['w']*((m['b']==i)&(m['w']>0))).sum(1)[:,None]; Q+=w*(p@R+s); N+=w*(n@R)
        for c,q in((0,~cut),(1,cut)):
            if not q.any(): continue
            v=np.c_[t[q].reshape(-1),(m['tu'][q].reshape(-1,2)*[W,H]*8).round().astype(int)]; u,first,inv=np.unique(v,axis=0,return_index=True,return_inverse=True); i=u[:,0] # a point is another where its picture is
            out.append((c,dict(p=(Q/S@A.T)[i],n=(N@A.T)[i],uv=m['tu'][q].reshape(-1,2)[first],b=m['b'][i],w=m['w'][i],t=inv.reshape(-1,3).tolist())))
    return out
def joined(L):
    """every mesh of one material as one, so that few are drawn"""
    o=0; r={k:[] for k in 'pnbw'}; r['uv']=[]; r['t']=[]; d=max(m['b'].shape[1] for _,m in L)
    for _,m in L:
        for k in 'pn': r[k].append(m[k])
        r['uv'].append(m['uv'])
        for k in 'bw': r[k].append(np.pad(m[k],((0,0),(0,d-m[k].shape[1]))))
        r['t']+=[[i+o for i in t] for t in m['t']]; o+=len(m['p'])
    return {k:(v if k=='t' else np.concatenate(v)) for k,v in r.items()}
def model(who,pages,src,out):
    donor=WHO[who]; name=f'{ID}_{who}1'; x=opened(gh2.read(src,own=True)); B0=rig.bones(x); B,M=g3.fit(x); by=dict(zip([n for _,n in x.entries],x.bodies)); inv=lambda i:M[i][0]; mi.bone_of=inv
    for s,j in(('L',len(mi.NAME)),('R',len(mi.NAME)+1)):
        k=F(s+'-upperlid'); M[j]=(k,*M[mi.IX['Bone_Head']][1:])
        b=mi.IX.get({'L':'c3debd8f','R':'39d180ec'}[s]) if who=='caseym' else None
        if b is not None: # the lid turns about the eye's middle
            R,t=M[j][1:]; at=mi.BIND[b][3]@R+t; p=B[k][0]; w=np.r_[B[k][2][:3],[at]]; B[k]=(p,rig.mul(w,rig.inv(B[p][2])),w)
    d=milo.Dir(); d.version=24; d.cls,d.name,d.hash=x.cls,name,x.hash; d.entries=[]; d.bodies=[]
    def named(b):
        for a,z in [(q,name) for q in dict.fromkeys((donor,x.name))]+[(f'../../anims/{donor}_{k}.milo',f'../../anims/{name}_{k}.milo') for k in('main','ui','fret','strum')]+[(f'../../../{donor[:-1]}1/anims/{donor[:-1]}1_{k}.milo',f'../../anims/{name}_{k}.milo') for k in('main','ui','fret','strum')]+[(f'../../anims/{donor}_viseme.milo',f'../../../{donor}/anims/{donor}_viseme.milo')]: b=b.replace(ps(a),ps(z))
        return b
    assert x.name not in{n for _,n in x.entries} # inside, some of GH2's are called otherwise than their files (rockabill1: rockabill): what hangs from that name must follow
    d.root=named(x.root); put=lambda c,n,b:(d.entries.append((c,n)),d.bodies.append(b)); new=[]; shadow=[]; tris=0
    for page in pages:
        L=posed(page,M)
        for cut in(0,1):
            q=[m for m in L if m[0]==cut]
            if not q: continue
            for v,f,bs,_ in mi.pieces([joined(q)],B):
                n=f'{who}.{len(new)}.mesh'; new.append((n,mi.mesh(v,f,bs,B,f'{who}_{page[0]}{"_cut" if cut else ""}.mat',n,name,float(cut)))); tris+=len(f)
                _,first,iv=np.unique(np.c_[np.round(v[:,:3]/2.2).astype(int),v[:,6:10].argmax(1)],axis=0,return_index=True,return_inverse=True); r=iv.reshape(-1)[f]; r=r[(r[:,0]!=r[:,1])&(r[:,1]!=r[:,2])&(r[:,0]!=r[:,2])]
                if len(r): n=f'{who}_shadow.{len(shadow)}.mesh'; shadow.append((n,mi.mesh(v[first],r,bs,B,'shadow.mat',n,name)))
    eyes=('L-eye.mesh','R-eye.mesh','eye-L.mesh','eye-R.mesh','l-eye.mesh','r-eye.mesh','goth2_EyeL.mesh','goth2_EyeR.mesh'); tex=next(n for c,n in x.entries if c=='Tex'); mat=next(n for k in('torso','body.mat') for c,n in x.entries if c=='Mat' and k in n)
    gone={n for c,n in x.entries if c=='Mesh' and not n.startswith(('bone_','spot_')) and n not in eyes}|{n for c,n in x.entries if c=='Tex' or c=='Mat' and n!='shadow.mat'}
    for (c,n),b in zip(x.entries,x.bodies):
        if n in gone: continue
        if n in eyes: # theirs are in the head; GH2's stay for what looks about, unseen
            r=milo.R(b); r.take(113); r.u32(); r.str(); r.u8(); r.str(); r.u32(); b=b[:r.o]+b'\0'+b[r.o+1:]
            for g in gone: b=b.replace(ps(g),ps(who+'_a.mat'))
        elif c in('Trans','Mesh') and n in B: b=mi.with_local(b,c,B[n][1],B[n][2])
        if c=='CharHair': b=g3.hung(b,B0,B)
        if c=='Group': b=g3.group(b,[q for q,_ in(shadow if 'shadow' in n else new)])
        for g in gone: assert ps(g) not in b,(n,g)
        put(c,n,named(b))
    for k,P,px,_ in pages:
        t=f'{who}_{k}'; put('Tex',t+'.tex',texture(by[tex],t,P,px))
        for c in(0,1): put('Mat',t+('_cut' if c else '')+'.mat',g3.material(by[mat],t+'.tex',c))
    for n,b in new+shadow: put('Mesh',n,b)
    assert len({n for _,n in d.entries})==len(d.entries); b=milo.write(d); open(out,'wb').write(b); print(name,len(b)>>10,'KB,',len(new),'meshes',tris,'triangles; of',donor)
# --- its highway and the loading screen's photos ---
def look(L,pages,W,H,c,span,yaw=0,pitch=0,roll=0):
    """of each dot of a view: colour, normal, depth, material. L: dicts of p n t tu page mat, facing +z with y up, in metres"""
    a,b,g=np.radians([yaw,pitch,roll]); R=np.array([[np.cos(a),0,np.sin(a)],[0,1,0],[-np.sin(a),0,np.cos(a)]])@np.array([[1,0,0],[0,np.cos(b),np.sin(b)],[0,-np.sin(b),np.cos(b)]])@np.array([[np.cos(g),np.sin(g),0],[-np.sin(g),np.cos(g),0],[0,0,1]])
    k=H/span; alb=np.zeros((H,W,3)); nor=np.zeros((H,W,3)); dep=np.full((H,W),-1e9); mat=np.zeros((H,W),'i8')
    for m in L:
        P,px=pages[m['page']]; h,w=px.shape; q=(m['p']-c)@R; n=m['n']@R; X=W/2+q[:,0]*k; Y=H/2-q[:,1]*k; Z=q[:,2]
        for t,uv in zip(m['t'],m['tu']):
            x,y,z=X[t],Y[t],Z[t]; D=(y[1]-y[2])*(x[0]-x[2])+(x[2]-x[1])*(y[0]-y[2]); x0,x1=int(max(x.min(),0)),int(min(x.max()+1,W-1)); y0,y1=int(max(y.min(),0)),int(min(y.max()+1,H-1))
            if abs(D)<1e-9 or x0>x1 or y0>y1: continue
            gx,gy=np.meshgrid(np.arange(x0,x1+1),np.arange(y0,y1+1)); u=((y[1]-y[2])*(gx-x[2])+(x[2]-x[1])*(gy-y[2]))/D; v=((y[2]-y[0])*(gx-x[2])+(x[0]-x[2])*(gy-y[2]))/D; e=1-u-v; d=u*z[0]+v*z[1]+e*z[2]
            ok=(u>=-1e-4)&(v>=-1e-4)&(e>=-1e-4)&(d>dep[gy,gx])
            if not ok.any(): continue
            B=np.stack([u[ok],v[ok],e[ok]],1); yy,xx=gy[ok],gx[ok]; s=B@uv*[w,h]-.5; i=np.floor(s).astype(int); f=s-i; g_=lambda a,b:P[px[(i[:,1]+b).clip(0,h-1),(i[:,0]+a).clip(0,w-1)]].astype(float)
            c4=(g_(0,0)*(1-f[:,:1])+g_(1,0)*f[:,:1])*(1-f[:,1:])+(g_(0,1)*(1-f[:,:1])+g_(1,1)*f[:,:1])*f[:,1:]; o=c4[:,3]>=64; r=B[o]@n[t]; r/=np.maximum(np.linalg.norm(r,axis=1,keepdims=True),1e-9); r[r[:,2]<0]*=-1
            alb[yy[o],xx[o]]=c4[o,:3]/255; nor[yy[o],xx[o]]=r; dep[yy[o],xx[o]]=d[ok][o]; mat[yy[o],xx[o]]=m['mat']
    return alb,nor,dep,mat
def seen(pages): return [dict(m,page=i) for i,p in enumerate(pages) for m in p[3]],[(p[1],p[2]) for p in pages]
HIGHWAY={'caseym':('d_ghm','casey'),'midoribh':('d_wt','midori'),'midoripet':('d_wt','midori'),'midoricap':('d_wt','midori'),'judybh':('d_wt','judy'),**{f'{n}{k}':('d_wt',n) for n,k in neo.QUEUE if n in('axel','casey','izzy','johnny','lars')}} # Clive, Eddie and Pandora have none on any of the discs: GH2's own for them
def pictures(who,pages,out):
    import pics; pics.SWAP=1; own=f'track/surfaces/gen/{WHO[who]}_keep.bmp_ps2'
    if who in HIGHWAY: d,n=HIGHWAY[who]; im=neo.sixteen(neo.disc(d).pak(f'pak/models/highway/highway_{n}.pak.ps2')['.img']); im.save(T+f'neo_{who}_highway.png'); b=pics.bmp(im.resize((128,256),Image.LANCZOS),own,8)
    else: b=gh2.read(own,own=True)
    open(out+'highway.bmp','wb').write(b); L,P=seen(pages); h=np.linalg.inv(mi.REST[4][mi.IX['Bone_Head']])[3,1]+mi.BIND[mi.IX['Bone_Head']][3,2]/S-np.linalg.inv(mi.REST[4][mi.IX['Bone_Head']])[3,1]; sh=[]; l=np.array([-.55,.45,.7]); l/=np.linalg.norm(l)
    for i,(y,span,yaw,pitch,roll) in enumerate(((.02,.62,25,0,-6),(.06,.30,-30,4,5),(-.30,1.15,-20,-6,8),(.05,.40,55,0,-4))):
        a,n,d,m=look(L,P,256,256,np.array([0,h+y,0]),span,yaw,pitch,roll); g=(a@[.3,.59,.11])*(.35+.95*np.clip(n@l,0,1)); gy=np.linspace(0,1,256)[:,None]; g=np.where(d<-1e8,.16+.22*gy,g); q=Image.fromarray((g.clip(0,1)*255).astype('u1')).resize((128,128),Image.LANCZOS)
        q=ImageOps.colorize(ImageOps.autocontrast(q,1),(0,0,0),(214,205,196),(98,90,82)); sh.append(q); open(out+f'photo{i}.bmp','wb').write(pics.bmp(q,f'ui/image/og/gen/photo_{WHO[who]}{i}_keep.bmp_ps2',4))
    o=Image.new('RGB',(512,128)); [o.paste(q,(128*i,0)) for i,q in enumerate(sh)]; o.save(T+f'neo_{who}_photos.png')
if __name__=='__main__':
    for who in sys.argv[1:] or WHO:
        pages=dressed(who); import pickle; pickle.dump((pages,mi.BIND[mi.IX['Bone_Head']][3]/S),open(T+f'neo_{who}.pkl','wb')); O=T+f'pack_{ID}/characters/{who}1/'; os.makedirs(O,exist_ok=True)
        for s,n in((WHO[who],'model'),(WHO[who]+'_ui','menu')): model(who,pages,f'char/{WHO[who]}/og/gen/{s}.milo_ps2',O+n+'.milo')
        pictures(who,pages,O)
