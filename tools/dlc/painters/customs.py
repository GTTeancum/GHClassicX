"""Repaints of Rock Band 2's Strats (its models as they are): a picture of 512 for each"""
import os,sys; D_=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[D_,os.path.dirname(D_)]
import numpy as np,rbg,milo; from fenders import picture; from PIL import Image,ImageDraw,ImageFont,ImageFilter
N=512
def up(a): 
    a=np.asarray(a,'f4'); one=a.ndim==2; a=a[...,None] if one else a
    o=np.stack([np.asarray(Image.fromarray(a[...,c]).resize((N,N),Image.BICUBIC)) for c in range(a.shape[2])],-1).clip(0,1); return o[...,0] if one else o
def model(m):
    x=milo.parse(open(rbg.B+f'{m}/gen/{m}_resource.milo_wii','rb').read()); return next(rbg.mesh(b) for (c,n),b in zip(x.entries,x.bodies) if c=='Mesh' and 'strings' not in n)
def source(m):
    g=rbg.B+f'{m}/paint/gen/'; a,b=picture(g+m+'_paint_diff.bmp_wii'); k,_=picture(g+m+'_paint_mask.bmp_wii'); return up(a),up(b),up(k[...,1])
def parts(q):
    p=np.round(q.v['p'],3); u,inv=np.unique(p,axis=0,return_inverse=True); inv=inv.reshape(-1); par=list(range(len(u)))
    def f(a):
        while par[a]!=a: par[a]=par[par[a]]; a=par[a]
        return a
    for t in inv[q.f]: par[f(t[0])]=f(t[1]); par[f(t[1])]=f(t[2])
    g={}
    for i,t in enumerate(q.f): g.setdefault(f(inv[t[0]]),[]).append(i)
    return sorted(g.values(),key=lambda v:-len(v))
def cover(q,faces):
    im=Image.new('L',(N,N)); d=ImageDraw.Draw(im)
    for t in q.f[faces]: d.polygon([tuple(x) for x in (q.v['uv'][t]*N)],fill=255,outline=255)
    return np.asarray(im)>0
def grow(m,n):
    return np.asarray(Image.fromarray((m*255).astype('u1')).filter(ImageFilter.MaxFilter(2*n+1)))>0
def classes(q):
    P=parts(q); body=cover(q,P[0]); neck=cover(q,P[1]); hw=np.zeros_like(body)
    for g in P[2:]: hw|=cover(q,g)
    return body,neck,hw
def enclosed(m): # the mask's bare spots inside the paint: jack, plate, screws
    from collections import deque
    o=m>.5; out=np.zeros_like(o); dq=deque([(0,N//2),(N-1,0),(0,0),(N-1,N-1)]); 
    for s in list(dq):
        if o[s]: out[s]=True
    while dq:
        y,x=dq.popleft()
        for a,b in((y+1,x),(y-1,x),(y,x+1),(y,x-1)):
            if 0<=a<N and 0<=b<N and o[a,b] and not out[a,b]: out[a,b]=True; dq.append((a,b))
    return np.where(grow(out,2),0,m)
lum=lambda a:a@np.array([.3,.59,.11],'f4')
rgb=lambda *c:np.array(c,'f4')/255
def flakes(seed,mean,spread,bright): # metal flake: every speck its own shade, now and then one that catches the light
    r=np.random.default_rng(seed); k=np.clip(r.normal(0,1,(N,N)),-1.6,2.2)[...,None]; o=rgb(*mean)*(1+spread*k); hit=r.random((N,N))<.05; o[hit]=rgb(*bright)*r.uniform(.75,1,(int(hit.sum()),1)); return o.clip(0,1)
def paint(which):
    m='stratocaster01' if which=='blue_sss' else 'stratocaster02'; q=model(m); a1,_,_=source('stratocaster01'); a2,g2,k2=source('stratocaster02'); a=a1 if m.endswith('1') else a2
    body,neck,hw=classes(q); bare=enclosed(k2)[...,None]; F=lambda im,f:im.filter(f); gi=Image.fromarray((g2*255).astype('u1')); gi=F(F(gi,ImageFilter.MaxFilter(9)),ImageFilter.MinFilter(9)); guard=np.clip((np.asarray(gi)/255.-.5)*2.2+.5,0,1).astype('f4')[...,None]; r=np.random.default_rng(5); black=which=='black_hss'
    # whatever is on neither body nor neck: metal and plastic
    L=lum(a)[...,None]; metal=np.repeat(.03+.24*L**2,3,2)*rgb(250,250,255) if black else np.repeat(np.clip(L*1.02,0,1),3,2)
    o=metal.copy(); s=N/256
    knobs=np.zeros((N,N),bool)
    for g in parts(q)[2:]:
        u=q.v['uv'][np.unique(q.f[g])]*256
        if abs(u.max(0)-[134,239]).max()<1: knobs|=cover(q,g)
    def box(x0,y0,x1,y1): z=np.zeros((N,N),bool); z[int(y0*s):int(y1*s),int(x0*s):int(x1*s)]=True; return z
    single,hum,knob,tip=box(49,235,81,250),box(207,198,224,256),box(104,200,120,230),box(0,242,11,256)
    if black:
        o[single]=a2[single]*.9+.02; o[single&~box(52,237,79,248)]=.04
        t=(lum(a1)<.5)&knob; o[knobs]=.055; o[knob]=.055; o[t]=.72; v=lum(a2); poles=box(209.5,205,220,249); o[hum]=.045; o[hum&poles]=(a2*.85+.03)[hum&poles]
        o[tip]=.05
    else:
        o[single]=a1[single]
        o[knobs]=.92; t=(lum(a1)<.5)&knob; o[knob]=.92; o[t]=.2; o[tip]=rgb(238,238,232)
        if m.endswith('2'): v=lum(a2)[...,None]; w=np.repeat(.93-.5*v,3,2); poles=box(209.5,205,220,249); o[hum]=.9; o[hum&poles]=w[hum&poles]
    o[box(86,241,99.5,248)]=rgb(232,228,216) # the nut
    # neck: body 2's clean back, body 1's dots and plain head
    board=box(0,0,173.5,42); head=np.zeros((N,N),bool); d=Image.new('L',(N,N)); ImageDraw.Draw(d).polygon([(int(x*N/768),int(y*N/768)) for x,y in((640,112),(730,55),(768,60),(768,768),(660,768),(660,690),(690,560),(606,296),(640,240))],fill=255); head=np.asarray(d)>0
    nk=a2.copy(); b=a1.copy(); warm=rgb(255,214,170) if black else rgb(255,205,170); lv=lum(b)[...,None]; wood=(b**(.62 if black else .75))*warm*(1.02 if black else .95); nk[board]=np.where(lv>.5,b,wood)[board]
    maple=rgb(238,212,176) if black else rgb(222,188,142); grain=np.asarray(Image.fromarray(r.normal(0,1,(N//32,N)).astype('f4')).resize((N,N),Image.BICUBIC))[...,None]*.018
    dark=(lum(a1)<.28)&box(210,15,243,46) # the truss rod's slot and the edge of the board by the nut
    h=np.clip(maple*(1+grain),0,1); nk[head]=h[head]; nk[dark&head]=a1[dark&head]
    k=(np.clip((lum(a2)-.16)/.5,0,1)*(box(214,92,242,190)|box(229,213,246,234)))[...,None]; nk=nk*(1-k)+rgb(18,16,16)*k # the maker's own words, light on body 2's black head
    # body: paint under its own shading, pickguard, bare metal
    shade=np.clip(lum(a2)[...,None],0,1); line=np.clip((shade-.55)/.4,0,1)
    if black: coat=flakes(1,(15,15,19),.20,(40,42,52)); plate=flakes(2,(84,77,67),.42,(176,168,152))*np.where(shade<.9,.55,1); inlay=.03+.22*lum(a2)[...,None]**2
    else: coat=flakes(3,(15,17,116),.06,(26,32,150)); plate=np.repeat(shade,3,2)*rgb(244,244,240); inlay=np.clip(lum(a2)[...,None],0,1)*.8
    skin=(coat*(.35+.65*shade))*(1-guard)+plate*guard; skin=skin*(1-bare)+inlay*bare
    B=grow(body,3)&~grow(neck,1)&~(hw&~body); K=grow(neck,3)&~body; o[B]=skin[B]; o[body&~neck]=skin[body&~neck]; o[K]=nk[K]
    H=hw&body; print(which,'hardware and body share',int(H.sum()),'neck and hardware',int((hw&neck).sum()))
    return q,o.clip(0,1).astype('f4')
