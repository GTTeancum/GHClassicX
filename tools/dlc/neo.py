"""Guitar Hero World Tour's, Metallica's and Band Hero's PS2 discs, read: their files, packages and pictures, and a person put
together from what their own scripts say they wear (neo.person). The discs' images are in folders under DLC_WORK/../: d_wt, d_ghm, d_bh."""
import os,sys,glob,struct,zlib,numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; sys.path.insert(0,HERE)
import ngc
DISCS=os.environ.get('DLC_DISCS',WORK+'../').replace('\\','/').rstrip('/')+'/'
def crc(s): return zlib.crc32(s.lower().replace('/','\\').encode())^0xffffffff
KIND={crc(x):x for x in('.skin','.stex','.ske','.qb','.tex','.scn','.col','.mdl','.cas','.img','.last','last')}
# --- files ---
class Disc:
    def __init__(s,name):
        s.f=open(glob.glob(DISCS+name+'/*.iso')[0],'rb'); s.f.seek(16*2048); v=s.f.read(2048); top={}
        s.f.seek(struct.unpack_from('<I',v,158)[0]*2048); d=s.f.read(struct.unpack_from('<I',v,166)[0]); i=0
        while i<len(d):
            n=d[i]
            if not n: i=(i//2048+1)*2048; continue
            top[d[i+33:i+33+d[i+32]].decode('latin1').split(';')[0].upper()]=(struct.unpack_from('<I',d,i+2)[0]*2048,struct.unpack_from('<I',d,i+10)[0]); i+=n
        s.f.seek(top['DATAP.HED'][0]); h=s.f.read(top['DATAP.HED'][1]); s.wad=top['DATAP.WAD'][0]; s.at={}; i=0
        while i+8<len(h):
            a,z=struct.unpack_from('<II',h,i)
            if a==0xffffffff: break
            j=h.index(b'\0',i+8); s.at[h[i+8:j].decode('latin1').lower().replace('\\','/').strip('/')]=(a,z); i=(j+4)&~3
    def get(s,n): a,z=s.at[n]; s.f.seek(s.wad+a*2048); return s.f.read(z)
    def pak(s,n):
        """what is in a package, by kind"""
        d=s.get(n); o=0; r={}
        while o+32<=len(d):
            ty,at,z,_,_,_,_,fl=struct.unpack_from('<8I',d,o); t=KIND.get(ty,hex(ty))
            if t in('.last','last'): break
            r[t]=d[o+at:o+at+z]; o+=32+(160 if fl&32 else 0)
        return r
# --- pictures: sent to the PS2's memory as if of whole colours, so their dots lie as its pages have them ---
def un8(px,w,h):
    y,x=np.mgrid[0:h,0:w]; sw=(((y+2)>>2)&1)*4; py=(((y&~3)>>1)+(y&1))&7
    return px[(y&~15)*w+(x&~15)*2+py*w*2+((x+sw)&7)*4+((y>>1)&1)+((x>>2)&2)]
B32=np.array([[0,1,4,5,16,17,20,21],[2,3,6,7,18,19,22,23],[8,9,12,13,24,25,28,29],[10,11,14,15,26,27,30,31]])
C32=np.array([[0,1,4,5,8,9,12,13],[2,3,6,7,10,11,14,15]])
B4=np.array([[0,2,8,10],[1,3,9,11],[4,6,12,14],[5,7,13,15],[16,18,24,26],[17,19,25,27],[20,22,28,30],[21,23,29,31]])
_a=[0,8,32,40,64,72,96,104]; _s=_a[4:]+_a[:4]; _r=lambda b,o:[v+o+k for k in(0,2,4,6) for v in b]
_q=[_r(_a,0),_r(_a,16),_r(_s,1),_r(_s,17),_r(_s,128),_r(_s,144),_r(_a,129),_r(_a,145)]; C4=np.array(_q+[[v+256 for v in r] for r in _q])
def un4(d,w,h):
    y,x=np.mgrid[0:h,0:w]; n=B4[y//16,x//32]*512+C4[y%16,x%32] if (w,h)==(64,32) else None
    if n is not None: # so small a one was sent as if of sixteen bits
        Y,X=np.mgrid[0:16,0:32]; m=np.zeros(1024,'<u2'); r=np.array([0,2,8,10,16,18,24,26]); m[np.array([[0,2],[1,3]])[Y//8,X//16]*128+(Y%8//2)*32+np.array([np.r_[r,r+1],np.r_[r+4,r+5]])[Y%2,X%16]]=np.frombuffer(d,'<u2',512).reshape(16,32); return m.view('u1')[n>>1]>>((n&1)*4)&15
    W,H=w//2,h//4; bw=max(1,(w+127)//128); y,x=np.mgrid[0:H,0:W]; mem=np.zeros(((H+31)//32*bw+1)*2048,'<u4')
    mem[((y//32)*bw+x//64)*2048+B32[y%32//8,x%64//8]*64+(y%8//2)*16+C32[y%2,x%8]]=np.frombuffer(d,'<u4',W*H).reshape(H,W); m=mem.view('u1')
    y,x=np.mgrid[0:h,0:w]; n=((y//128)*bw+x//128)*16384+B4[y%128//16,x%128//32]*512+C4[y%16,x%32]; return m[n>>1]>>((n&1)*4)&15
def pictures(x):
    """key: its dots, four bytes each (128 is all there)"""
    n,base=struct.unpack_from('<I',x,4)[0],struct.unpack_from('<I',x,12)[0]; O={}
    for i in range(n):
        o=0x60+0x40*i; key=struct.unpack_from('<I',x,o)[0]; t,=struct.unpack_from('<Q',x,o+16); pa,pz,ca,cz=struct.unpack_from('<4I',x,o+40)
        w,h,psm=1<<(t>>26&15),1<<(t>>30&15),t>>20&63; c=np.frombuffer(x,'u1',cz,base+ca)
        if t>>51&15: q=c.view('<u2').astype(int); c=np.stack([(q&31)*255//31,(q>>5&31)*255//31,(q>>10&31)*255//31,(q>>15)*128],1).astype('u1')
        p=c.reshape(-1,4); b=x[base+pa:base+pa+pz]
        if psm==0x14: O[key]=p[un4(b,w,h)]; continue
        p=np.r_[p,np.zeros((256-len(p),4),'u1')]; q=p.copy()
        for i in range(0,256,32): q[i+8:i+16],q[i+16:i+24]=p[i+16:i+24],p[i+8:i+16]
        px=np.frombuffer(b,'u1'); O[key]=q[un8(px,w,h) if w>=16 and h>=16 and (w,h)!=(64,128) else px.reshape(h,w)] # the smallest are of one colour; those of 64 by 128 lie in plain rows
    return O
# --- bodies ---
def skins(s):
    """[(material, its picture, the mesh as ngc.part has it)]"""
    b,a=struct.unpack_from('<2I',s,4); M={struct.unpack_from('<I',s,0x2c+0x40*i)[0]:struct.unpack_from('<I',s,0x48+0x40*i)[0] for i in range(a)}; o=0x30+0x40*a+0x50*b; out=[]
    for i in range(b):
        n=struct.unpack_from('<I',s,0x30+0x40*a+0x50*i+8)[0]; t,=struct.unpack_from('<I',s,o); z=(t&0xffff)*16; assert t>>28&7==6 and z and n in M
        m,=ngc.part(s[o:o+16+z]); out.append((n,M[n],m)); o+=16+z
    return out
LANKY={'Head':(.01,.01,.01),'Neck':(0,-.5,-.5),'Chest':(0,-.2,-.15),'Stomach_Upper':(0,-.1,-.1),'Stomach_Lower':(0,-.1,-.1),'Pelvis':(0,-.1,-.1),'Twist_Bicep_Top_R':(0,-.3,-.25),'Bicep_R':(0,-.2,-.2),'Forearm_R':(0,-.2,-.2),
 'Twist_Bicep_Top_L':(0,-.3,-.25),'Bicep_L':(0,-.2,-.2),'Forearm_L':(0,-.2,-.2),'Thigh_R':(0,-.4,-.4),'Thigh_L':(0,-.4,-.4),'Knee_R':(0,-.15,-.15),'Knee_L':(0,-.15,-.15),'Ankle_L':(0,.1,.2),'Ankle_R':(0,.1,.2)} # Clive's, in both games
# (disc, skeleton, whether a man, how the body differs, [(part, {material: its colour})]), from preset_musician_profiles_modifiable and car_parts
WHO={
'clivewt':('d_wt','guitarist_skeleton0m',LANKY,[('characters/head_swaps/m_head_clive',{}),('male/acc03/m_clsc_glasses_avtr',{}),('male/fhair/m_clsc_fhair_stache02',{}),('male/hair/m_clsc_hair_country',{}),
  ('male/legs/m_clsc_legs_whtbells',{0x5d418d9d:(30,30,30)}),('male/shoes/m_clsc_shoe_whtboot',{}),('male/torso/m_clsc_torso_clrdjakt',{0x64afbabc:(123,55,19),0x14489a8d:(75,75,75)})]),
'clivem':('d_ghm','guitarist_skeleton0m',LANKY,[('characters/head_swaps/m_head_clive',{}),('male/acc03/m_pop_glasses_riot',{0x6190d72c:(75,75,75)}),('male/acc01/m_punk_acc_lrings',{}),('male/acc02/m_clsc_accs_rbracelet',{}),
  ('male/fhair/m_clsc_fhair_stache01',{0x25e1c15f:(51,16,5)}),('male/hair/m_clsc_hair_country',{}),('male/legs/m_clsc_legs_ltjeans',{0x1d060d48:(30,30,30),0x7e327929:(92,70,52)}),
  ('male/shoes/m_rock_shoe_spur',{0xaa452953:(205,171,135),0xf4796667:(205,171,135)}),('male/torso/m_clsc_torso_confed',{0xdf4ba90d:(75,75,75),0x6d28ff4e:(40,40,40)})]),
'caseym':('d_ghm','guitarist_skeleton0f',{},[('characters/head_swaps/f_head_casey',{}),('female/acc01/f_rock_acc_lstrap',{0xab9da4a7:(50,50,50)}),('female/acc02/f_punk_acc_rglvwatch',{}),
  ('female/hair/f_metl_hair_ponytail',{0x6bc41929:(252,173,84)}),('female/legs/f_rock_legs_ripjeans',{0xd3d06854:(30,30,30)}),('female/shoes/f_rock_shoes_canvas',{}),
  ('female/torso/f_mtl_torso_acid',{0xb119966b:(94,136,191),0xe8e97000:(255,255,255),0xb177f230:(150,177,213),0x4556f28e:(255,255,255)})]),
'midoribh':('d_bh','skeleton_gh_rocker_midori_1',{},[('characters/midori_1',{})]),
'midoripet':('d_bh','skeleton_gh_rocker_midori_1',{},[('characters/midori_3',{})]),
'midoricap':('d_bh','skeleton_gh_rocker_midori_1',{},[('characters/midori_4',{})]),
'judybh':('d_bh','skeleton_gh_rocker_judy_1',{},[('characters/judy_5',{})]),
}
QUEUE=[(n,int(k)) for n,l in dict(axel='24',casey='45',clive='13',eddie='3',izzy='24',johnny='5',lars='12',pandora='234').items() for k in l] # more of Band Hero's: axel2 is its axel_2
WHO.update({f'{n}{k}':('d_bh',f'skeleton_gh_rocker_{n}_1',{},[(f'characters/{n}_{k}',{})]) for n,k in QUEUE})
_disc={}
def disc(n):
    if n not in _disc: _disc[n]=Disc(n)
    return _disc[n]
def skeleton(who): return ngc.skeleton(disc(WHO[who][0]).pak(f'pak/skeletons/{WHO[who][1]}.pak.ps2')['.ske'])
def person(who):
    """[dict(p n uv b w t, part, mat, tex: its picture, tint)], in the skeleton's own place, as wide and as thin as they are"""
    d,_,build,L=WHO[who]; R=skeleton(who); out=[]; at=[np.linalg.inv(m) for m in R[4]]; K=[np.array(build.get(n[5:],(0,0,0)))+1. for n in R[0]]
    for part,tint in L:
        P=disc(d).pak(f'pak/car/{part}.pak.ps2'); T=pictures(P['.stex']); T[0]=np.full((8,8,4),(70,70,70,128),'u1') # 0: a part without a picture
        for mat,tex,m in skins(P['.skin']):
            p,n,b,w=(np.array(m[k],float) for k in 'pnbw'); b=b.astype(int); u=np.array(m['uv']); u=np.where(u>8,u-16,u)
            if build:
                q=np.zeros_like(p); v=np.zeros_like(n); h=np.c_[p,np.ones(len(p))]
                for i in np.unique(b[w>0]):
                    M=at[i]; I=R[4][i]; l=(h@I)[:,:3]*K[i]; c=l@M[:3,:3]+M[3,:3]; e=(n@I[:3,:3])/K[i]@M[:3,:3]
                    k=(w*((b==i)&(w>0))).sum(1)[:,None]; q+=k*c; v+=k*e
                p,n=q,v
            n/=np.maximum(np.linalg.norm(n,axis=1,keepdims=True),1e-6); out.append(dict(p=p,n=n,uv=u,b=b,w=w,t=np.array(m['t']).reshape(-1,3),part=part.split('/')[-1],mat=mat,key=tex,tex=T[tex],tint=tint.get(mat)))
    return R,out
def sixteen(x):
    """a highway's .img: 256 by 256 in rows from the bottom up, its 256 colours of sixteen bits"""
    from PIL import Image
    q=np.frombuffer(x,'<u2',256,192).astype(int); c=np.stack([(q&31)*255//31,(q>>5&31)*255//31,(q>>10&31)*255//31],1).astype('u1'); d=c.copy()
    for i in range(0,256,32): d[i+8:i+16],d[i+16:i+24]=c[i+16:i+24],c[i+8:i+16]
    return Image.fromarray(d[np.frombuffer(x,'u1',65536,struct.unpack_from('<I',x,20)[0]).reshape(256,256)][::-1])
