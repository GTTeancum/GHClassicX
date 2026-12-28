"""Merge the chosen parts on one skeleton -> char0.pkl"""
import os,sys; sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
from looks import *
def m4(a): m=np.eye(4); m[:4,:3]=np.asarray(a,'f8').reshape(4,3); return m
R='male/outfits/%s/%s/gen/%s_resource.milo_wii'; V='male/outfits/%s/gen/%s.milo_wii'
parts=[('head',D%11,None),('patch',F%(11,'flavorsaver'),None),('hair','male/outfits/hair/gen/ziggymullet_cowboy.milo_wii',None),
 ('torso',R%('torso','openshirt','openshirt'),V%('torso','openshirt_classicfloral')),('legs',R%('legs','leatherpants','leatherpants'),V%('legs','leatherpants_basicleather')),
 ('feet',R%('feet','cowboyboots','cowboyboots'),V%('feet','cowboyboots_western')),('hands','male/outfits/hands/gen/naked.milo_wii',None)]
TINT={'hair':(.17,.115,.08),'patch':(.17,.115,.08),'brow':(.17,.11,.08),'torso':(1,1,1),'legs':(.13,.14,.185),'feet':(.27,.15,.10)}
sk=load('male/gen/male_guitar.milo_wii')[3]; bodyskin=load('male/gen/male_guitar.milo_wii')[2]['torso_skin_base.tex'][1]
bind={}; par={}; geo={}; pics={}
def tinted(im,c,mask=None):
    o=im.astype('f4').copy(); t=np.clip(o[...,:3]*np.array(c)*1.5,0,255)
    k=1 if mask is None else np.array(Image.fromarray(mask[...,:3]).resize(im.shape[1::-1]).convert('L'),'f4')[...,None]/255; k=k if mask is None else 1-k # the mask is white where the picture keeps its own colour
    o[...,:3]=t*k+o[...,:3]*(1-k); return o.astype('u1')
from PIL import Image
def camo(h,w):
    from scipy.ndimage import gaussian_filter as G
    r=np.random.default_rng(7); c=np.full((h,w,3),(.42,.40,.27))
    for col,cut in(((.27,.29,.17),.25),((.25,.19,.12),.75),((.10,.10,.08),1.25)):
        n=G(r.standard_normal((h,w)),(7,11),mode='wrap'); c[n/n.std()>cut]=col
    return c
# goatee last, so the head's own face bones are the ones kept
for n,f,v in [p for p in parts if p[0]!='patch']+[p for p in parts if p[0]=='patch']:
    x,ms,ts,tr=load(f); vt=load(v)[2] if v else ts
    if v: print(n,'pictures',[(k,None if t[1] is None else t[1].shape) for k,t in vt.items()])
    for k,(l,w,p) in tr.items(): 
        if k not in sk and p: par.setdefault(k,p)
    for k,m in ms.items():
        for b,o in m.bones: bind.setdefault(b,np.linalg.inv(m4(o)))
    for k,m in ms.items():
        if '_LOD' in k or 'cap_' in m.mat or n=='hair' and 'cowboy' in m.mat or 'necklace' in m.mat or 'belt' in m.mat and 0: continue
        P=m.v['p'].astype('f8'); N=m.v['n'].astype('f8'); W=m.v['w'].astype('f8'); B=m.v['b']
        if m.bones:
            nm=[b for b,_ in m.bones]; q=np.zeros_like(P); s=np.zeros(len(P))
            fix=[m4(o)@bind[b] for b,o in m.bones]
            for j in range(4):
                ix=np.minimum(B[:,j],len(nm)-1); M=np.array(fix)[ix]; q+=W[:,j:j+1]*(np.einsum('ni,nij->nj',P,M[:,:3,:3])+M[:,3,:3])
            P=q
        else:
            nm=[m.parent]; W=np.tile([1.,0,0,0],(len(P),1)); B=np.zeros((len(P),4),int)
            # eyes and teeth hang from one bone, their points already in place
        mat=m.mat.replace('.mat','')
        if ('skin' in mat or not mat) and n!='head': key,im='body_skin',bodyskin
        elif n=='head':
            t={'eyes':'head_eye.tex','eyebrows':'head_eyebrows_diffuse.tex','mouth':'mouth.tex'}.get(mat,'head_head11_diffuse.tex'); key,im=mat,ts[t][1]
            if mat=='eyebrows': im=tinted(im,TINT['brow'])
        else:
            c=[t for t in vt if 'diff' in t and not (n=='hair' and 'cowboy' in t)][0]; mk=[t for t in vt if 'mask' in t and vt[t][1] is not None]; key=n; im=tinted(vt[c][1],TINT[n],None)
        pics[key]=im; g=geo.setdefault(key,dict(p=[],n=[],uv=[],w=[],b=[],f=[],c=0))
        g['p'].append(P); g['n'].append(N); g['uv'].append(m.v['uv']); g['w'].append(W); g['b']+=[[nm[min(int(i),len(nm)-1)] for i in r] for r in B]
        g['f'].append(m.f.astype(int)+g['c']); g['c']+=len(P)
for g in geo.values():
    for k in('p','n','uv','w','f'): g[k]=np.concatenate(g[k])
# every bone of the game's guitarist, rest places taken from the parts where they say
want=set(bind); names=[]
for b in list(bind):
    q=b
    while q and q not in names:
        names.append(q); q=sk[q][2] if q in sk and q!='bone_hair.mesh' else par.get(q,'bone_head.mesh' if 'hair' in q else '')
        if q not in sk and q not in par and q not in bind: break
for b in sk:
    if b.startswith('bone_') and b not in names: names.append(b)
def parent(b):
    p=sk[b][2] if b in sk and b!='bone_hair.mesh' else par.get(b,'')
    if b=='bone_hair.mesh': p='bone_head.mesh'
    return p if p in names else None
rest={}
def world(b):
    if b in rest: return rest[b]
    if b in bind: r=bind[b]
    else: p=parent(b); r=m4(sk[b][0])@world(p) if p else m4(sk[b][1])
    rest[b]=r; return r
for b in names: world(b)
bones=[(b,parent(b),rest[b]) for b in names]
tri=sum(len(g['f']) for g in geo.values()); print('bones',len(bones),'used by skin',len({b for g in geo.values() for r,w in zip(g['b'],g['w']) for b,q in zip(r,w) if q>0}),'tris',tri,'verts',sum(g['c'] for g in geo.values()),{k:(len(g['f']),pics[k].shape) for k,g in geo.items()}); print('roots',[b for b,p,_ in bones if not p])
exec(open(OWN+'extra.py').read())
print('HAIR',geo['hair']['p'].min(0).round(2),geo['hair']['p'].max(0).round(2),sorted({b for r,w in zip(geo['hair']['b'],geo['hair']['w']) for b,q in zip(r,w) if q>0}),[(b,rest[b][3,:3].round(2).tolist()) for b in names if 'hair' in b]);
pickle.dump((geo,pics,bones),open(OUT+'char0.pkl','wb'))
