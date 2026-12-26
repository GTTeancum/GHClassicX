"""An HH Telecaster: Rock Band 2's Tele 1 with Tele 4's humbuckers and short bridge, Tele 6's clean finish; black guard and metal, the maple and rosewood of the black HSS Strat"""
import customs; from customs import *; from types import SimpleNamespace as NS
from PIL import ImageFilter
FROM01,FROM04=(12,13,14,35,*range(43,49)),(21,36,37,38,*range(46,52))
def model():
    a,b=customs.model('telecaster01'),customs.model('telecaster04'); pa,pb=parts(a),parts(b)
    fa=np.concatenate([a.f[g] for i,g in enumerate(pa) if i not in FROM01]); fb=np.concatenate([b.f[pb[i]] for i in FROM04])
    f=np.concatenate([fa.astype('i4'),fb.astype('i4')+len(a.v)]); use,inv=np.unique(f,return_inverse=True); v=np.concatenate([a.v,b.v])[use]
    return NS(v=v,f=inv.reshape(-1,3).astype(a.f.dtype),local=a.local)
def pic(m,f):
    g=rbg.B+f'{m}/{f}/gen/'; d=[z for z in os.listdir(g) if '_mask' not in z][0]; a,b=picture(g+d); return up(a),(up(b) if b is not None else np.zeros((N,N),'f4'))
def soft(m,n): return np.asarray(Image.fromarray((m*255).astype('u1')).filter(ImageFilter.GaussianBlur(n)))[...,None].astype('f4')/255
def box(x0,y0,x1,y1): # in 1024ths, as the pictures were looked at
    z=np.zeros((N,N),bool); z[y0*N//1024:y1*N//1024,x0*N//1024:x1*N//1024]=True; return z
COLOURS={ # words, kind, colour(s)
 'orange':('Metallic Orange','metal',(196,74,14),(255,150,60)),
 'butter':('Butterscotch Blonde','wood',(238,180,92)),
 'red':('Candy Apple Red','metal',(156,10,20),(225,50,50)),
 'white':('Arctic White','flat',(240,240,234)),
 'blue':('Lake Placid Blue','metal',(28,82,140),(90,150,205)),
 'burst':('3-Color Sunburst','burst',(214,52,22),(246,186,66))}
def paint(which):
    words,kind,*C=COLOURS[which]; q=model(); fin={'wood':'woodash','burst':'triburst'}.get(kind,'paint'); fin6='triburstblack' if kind=='burst' else fin
    a6,g6=pic('telecaster06',fin6); a4,w4=pic('telecaster04',fin); p6,guard=pic('telecaster06','paint'); p4,_=pic('telecaster04','paint'); a1,_=pic('telecaster01','paint'); s=customs.paint('black_hss')[1]
    P=parts(q); body=cover(q,P[0]); neck=cover(q,P[1]); hw=np.zeros_like(body)
    for g in P[2:]: hw|=cover(q,g)
    # Tele 6's picture has the bridge cover's hole and the old neck pickup in it: there Tele 4's, with its pickups' own shadows
    hole=soft(box(126,592,226,778),3); np4=soft(box(258,592,312,752),1.5); m=np.maximum(hole,np4)
    shade=lum(p6)[...,None]*(1-m)+lum(p4)[...,None]*m
    guard=np.maximum(guard,box(211,598,262,768)) # the notch the old bridge plate sat in
    guard=np.asarray(Image.fromarray((guard*255).astype('u1')).filter(ImageFilter.GaussianBlur(1.2)))/255.; guard=np.clip((guard-.5)*2.2+.5,0,1).astype('f4')[...,None]
    c=rgb(*C[0])
    if kind=='wood': w=a6*(1-hole)+a4*hole; l=lum(w)[...,None]; l=l/np.median(l[body]); coat=c*np.clip(1+.55*(l-1),.0,1.12)
    elif kind=='burst':
        # its two colours by the picture's own mark; the third is the black in it
        _,k6=pic('telecaster06',fin6); w=a6*(1-hole)+a4*hole; k=(k6[...,None])*(1-hole)+w4[...,None]*hole; coat=w*(rgb(*C[1])*(1-k)+rgb(*C[0])*k)
    elif kind=='metal': r=np.random.default_rng(7); coat=c*(1+.035*np.clip(r.normal(0,1,(N,N)),-2,2)[...,None]); hit=(r.random((N,N))<.03)[...,None]*r.uniform(.05,.22,(N,N,1)); coat=coat*(1-hit)+rgb(*C[1])*hit
    else: coat=np.zeros((N,N,3),'f4')+c
    if kind in('metal','flat'): coat=coat*(.25+.75*np.clip(shade,0,1))
    line=np.clip(1-np.abs(guard-.5)*2.6,0,1); plate=.045+.02*np.clip(shade,0,1); skin=coat*(1-guard)+plate*guard; skin=skin*(1-line*.8)+.74*line*.8 # the guard's pale middle ply
    sc=((lum(p6)<.45)&grow(guard[...,0]>.5,2)&~box(130,592,226,778)&~box(258,592,420,765))[...,None]; skin=np.where(sc,.33,skin)
    d=Image.new('L',(N*4,N*4)); ImageDraw.Draw(d).rounded_rectangle([z*2 for z in(95,811,223,861)],50,fill=255); ctrl=np.asarray(d.rotate(4,Image.BICUBIC,center=(159*2,836*2)).resize((N,N),Image.LANCZOS)).astype('f4')[...,None]/255; d=Image.new('L',(N*4,N*4)); ImageDraw.Draw(d).rounded_rectangle([z*2 for z in(99,815,219,857)],42,fill=255); inn=np.asarray(d.rotate(4,Image.BICUBIC,center=(159*2,836*2)).resize((N,N),Image.LANCZOS)).astype('f4')[...,None]/255; skin=skin*(1-ctrl)+(.15*(1-inn)+(.05+.05*np.clip(lum(p6)[...,None],0,1)**3)*inn)*ctrl
    pocket=box(375,625,412,722)|box(678,522,728,602); skin=np.where((pocket)[...,None],.03+.13*lum(p6)[...,None]**2,skin)
    fer=(lum(p6)<.55)&box(520,515,540,612); skin=np.where(fer[...,None],.05,skin)
    # metal and plastic: black
    L=lum(a1)[...,None]; o=np.repeat(.03+.17*L**2,3,2); L4=lum(a4)[...,None]
    for b in(box(740,374,846,718),box(538,802,716,1002)): o=np.where(b[...,None],.035+.12*L4,o)
    for b in(box(766,440,822,648),box(580,862,678,948)): o=np.where(b[...,None],.03+.75*np.clip((L4-.3)/.35,0,1),o)
    b=box(738,774,1000,1014); o=np.where(b[...,None],.03+.2*L4**1.5,o)
    # neck: the maple and the board of the black Strat
    maple=rgb(238,212,176); r=np.random.default_rng(5); grain=np.asarray(Image.fromarray(r.normal(0,1,(N//32,N)).astype('f4')).resize((N,N),Image.BICUBIC))[...,None]*.018
    board=box(0,0,668,158); head=box(838,0,1024,860); l=lum(a1)[...,None]; ref=float(np.median(l[box(330,240,600,310)])); nk=np.clip(maple*(1+grain)*np.clip(1+.5*(l/ref-1),.0,1.06),0,1); dark=np.clip((.42-l)/.14,0,1); nk=nk*(1-dark)+np.minimum(a1,.1)*dark
    old=lum(a1); src=np.asarray(Image.fromarray((s[2:76,6:344]*255).astype('u1')).resize((332,74),Image.BICUBIC))/255. # Strat's wood without its frets and dots: a clear run of it
    wood=s[12:70,280:296].mean(1); wood=rgb(104,71,50)*(1+.10*np.asarray(Image.fromarray(r.normal(0,1,(28,18)).astype('f4')).resize((N,N),Image.BICUBIC))[...,None]+.05*np.asarray(Image.fromarray(r.normal(0,1,(128,10)).astype('f4')).resize((N,N),Image.BICUBIC))[...,None]); bl=l/.20
    wood=wood*np.clip(.55+.45*bl,.45,1.1); fr=np.clip((l-.30)/.18,0,1); dots=np.clip((l-.62)/.12,0,1); wood=wood*(1-fr)+rgb(190,176,158)*fr; wood=wood*(1-dots)+rgb(240,236,226)*dots; nk=np.where(board[...,None],wood,nk)
    nut=box(218,970,328,1020); o=np.where(nut[...,None],rgb(232,228,216),o); nk=np.where(nut[...,None],rgb(232,228,216),nk)
    B=grow(body,3)&~grow(neck,1)&~(hw&~body); K=grow(neck,3)&~body; o=o.copy(); o[B]=skin[B]; o[body&~neck]=skin[body&~neck]; o[K]=nk[K]
    return q,o.clip(0,1).astype('f4')
def customs_mask():
    k,_=picture(rbg.B+'telecaster06/paint/gen/telecaster06_paint_mask.bmp_wii'); return up(k[...,1])
