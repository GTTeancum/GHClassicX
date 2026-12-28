"""Names of the pieces, and one as a picture-taker can read it"""
from pieces import *
import pickle
H='male/outfits/hair/gen/%s_resource.milo_wii'; F='male/outfits/facehair/gen/head_%d_%s.milo_wii'; D='male/outfits/heads/gen/head_%d.milo_wii'
BR=(.30,.17,.09); RED=(.45,.12,.05)
def piece(f,tint=None):
    x,ms,ts,tr=load(f); out=[]
    pics={k:v[1] for k,v in ts.items() if v[1] is not None}
    def pick(mat):
        c=[k for k in pics if 'comp' not in k and 'mask' not in k]
        key={'eyes.mat':'head_eye.tex','eyebrows.mat':'head_eyebrows_diffuse.tex','mouth.mat':'mouth.tex'}.get(mat)
        if key in pics: return pics[key]
        c2=[k for k in c if 'head_head' in k] or c
        return pics[c2[0]] if c2 else None
    for k,m in ms.items():
        if '_LOD' in k or not m.show and 0: continue
        w=m.world.reshape(4,3); p=m.v['p']@w[:3]+w[3] if not m.bones else m.v['p']
        out.append(dict(name=k,p=p,uv=m.v['uv'],f=m.f,mat=m.mat,im=pick(m.mat),tint=tint if ('hair' in m.mat or 'brow' in m.mat) else None))
    return out
