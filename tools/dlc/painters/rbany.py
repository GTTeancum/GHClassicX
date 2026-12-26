"""Any Rock Band 2 guitar or bass as it is: its meshes and each stock finish in chosen colours"""
import os,sys; D_=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[D_,os.path.dirname(D_)]
import struct
import numpy as np,rbg,milo; from fenders import picture,big; from PIL import Image
I=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/rb2/f/char/instruments/'
def folder(m): return next(I+k+'/'+m for k in('guitar','bass') if os.path.isdir(I+k+'/'+m))
def meshes(m):
    x=milo.parse(open(folder(m)+f'/gen/{m}_resource.milo_wii','rb').read()); return {n:rbg.mesh(b) for (c,n),b in zip(x.entries,x.bodies) if c=='Mesh'}
def finishes(m):
    o={}
    for d in sorted(os.listdir(folder(m))):
        g=folder(m)+f'/{d}/gen/'
        if d!='gen' and os.path.isdir(g) and any(z.endswith('.bmp_wii') for z in os.listdir(g)): o[d]=g
    return o
def files(m,f):
    g=next(v for k,v in finishes(m).items() if k==f or k.endswith('_'+f)); L=[z for z in os.listdir(g) if z.endswith('.bmp_wii') and 'clear' not in z]
    d=next(z for z in L if '_mask' not in z); k=next((z for z in L if '_mask' in z),None); return g+d,g+k if k else None
sq=lambda a,n=256: np.asarray(Image.fromarray((np.clip(a,0,1)*255).astype('u1')).resize((n,n),Image.BICUBIC)).astype('f4')/255
def stock(m,f,c1,c2='ffffff'):
    d,k=files(m,f); a,b=picture(d); a=sq(a); b=sq(b)[...,None]; c=lambda h:np.array([int(h[i:i+2],16)/255 for i in(0,2,4)],'f4')
    if k: keep=sq(picture(k)[0][...,1])[...,None]; tint=c(c1)*(1-b)+c(c2)*b
    else: keep=np.clip((b-.25)/.6,0,1) if m=='falconbass' else b; tint=c(c1)
    return np.clip(a*(tint*(1-keep)+keep),0,1)
def main(m): return next(x for n,x in meshes(m).items() if 'strings' not in n)
W,B,R,LB,SF,OW,SB='f2efe4','141416','8e0f1c','4f7fa8','8fc9b0','efe6cc','6fb0cc'; Y,E='e8962c','35100a'; w,k='f1ede0','1a1a1c'
L={ # model: (name, faces away, [(finish, first, second, words)])
'falcon':('Gretsch G6136T Falcon',0,[('paint','f7f3e6',w,'White'),('paint','17171a',w,'Black'),('paint','12492f',w,'Cadillac Green'),('paint','1b2f63',w,'Midnight Sapphire')]),
'5120':('Gretsch G5120 Electromatic',0,[('paint','d9541a',w,'Orange'),('paint','17171a',w,'Black'),('triburst',E,Y,'Sunburst'),('paint','4d6b45',w,'Aspen Green')]),
'jaguar01':("Fender Jaguar '62",0,[('tribursttortoise',Y,E,'3-Color Sunburst'),('paint',OW,w,'Olympic White'),('paint',R,w,'Candy Apple Red'),('paint',LB,w,'Lake Placid Blue'),('paint',SF,w,'Surf Green'),('paint',B,w,'Black')]),
'kingv03':('Jackson KV2T King V',0,[('paint',B,w,'Black'),('paint','f4f3ee',w,'Snow White'),('paint','c01018',w,'Ferrari Red'),('paint','1b3fa0',w,'Cobalt Blue'),('triburst',E,Y,'Sunburst')]),
'precision01':("Fender '62 Precision",0,[('tribursttotoise',Y,E,'3-Color Sunburst'),('paint',OW,w,'Olympic White'),('paint','b8242a',w,'Fiesta Red')]),
'precision02':('Fender Big Block Precision',0,[('paint',B,w,'Black'),('paint',R,w,'Candy Apple Red'),('paint','f0eee6',w,'White')]),
'precision04':("Fender '51 Precision",0,[('paint','e9b75e',k,'Butterscotch Blonde'),('sunburstwhite',Y,E,'2-Color Sunburst'),('paint',B,w,'Black')]),
'precision05':('Fender Standard Precision',0,[('triburstwhite',Y,E,'3-Color Sunburst'),('paint',B,w,'Black'),('paint',LB,w,'Lake Placid Blue'),('paint',R,w,'Candy Apple Red')]),
'jazz01':("Fender '62 Jazz",1,[('tribursttortoise',Y,E,'3-Color Sunburst'),('paint',OW,w,'Olympic White'),('paint',LB,w,'Lake Placid Blue')]),
'jazz02':("Fender '75 Jazz",0,[('woodash','eccb90',k,'Natural'),('triburstwhite',Y,E,'3-Color Sunburst'),('paint',B,w,'Black')]),
'jazz03':('Fender Jazz 24',0,[('woodmaple','a8231c',w,'Cherry'),('woodmaple','1e4f8c',w,'Blue'),('triburst',Y,E,'Sunburst')]),
'mustang01':('Fender Mustang Bass',0,[('paint','b8242a',w,'Fiesta Red'),('paint',SB,w,'Daphne Blue'),('paint',OW,k,'Vintage White')]),
'jaguarbass':('Fender Jaguar Bass',0,[('paint',k,R,'Candy Apple Red'),('tribursttortoise',Y,E,'3-Color Sunburst'),('paint',w,B,'Black')]),
'telebass':('Fender Telecaster Bass',0,[('paint','e9b75e',k,'Butterscotch Blonde'),('paint',B,w,'Black'),('triburstblack',Y,E,'3-Color Sunburst')]),
'doublebass':('Fender Doubleneck Bass',0,[('woodash','eccb90',k,'Natural Ash'),('doublebass',B,w,'Black'),('tribursttotoise',Y,E,'3-Color Sunburst')]),
'mb4':('MB-4 Bass',0,[('paint','23242a',w,'Black Metallic'),('paint','8a1420',w,'Metallic Red'),('paint','1f3f8c',w,'Metallic Blue')]),
'falconbass':('Gretsch White Falcon Bass',0,[('paint','f7f3e6',w,'White'),('paint','17171a',w,'Black')]),
'g6073':('Gretsch Electrotone Bass',0,[('triburst',E,Y,'Sunburst'),('paint','17171a',w,'Black'),('paint','d9541a',w,'Orange')]),
'kelly04':('Jackson Kelly Bass',0,[('paint',B,w,'Black'),('paint','f4f3ee',w,'Snow White'),('paint','c01018',w,'Red')]),
'c20bass':('Jackson C20 Concert Bass',0,[('paint',B,w,'Black'),('paint','8a1420',w,'Metallic Red'),('triburst',Y,E,'Sunburst')])}

import customs; from PIL import ImageFilter
def finish(m,i):
    f,a,b,_=L[m][2][i]; t=stock(m,f,a,b); S=lambda z:Image.fromarray((z*255).astype('u1')); B=lambda x0,y0,x1,y1:(slice(y0,y1),slice(x0,x1))
    if m in('precision01','jaguar01'):
        o=customs.N; customs.N=256; q=main(m); body,neck,hw=customs.classes(q); customs.N=o; h=hw&~body&~neck
        if m=='jaguar01': t[h]=stock(m,'paint',a,'f1ede0')[h]
        else: # chrome: its own dark picture made bright, the pickups' slot and the switch line stay
            v=t[h].mean(1,keepdims=True); lit=(v-np.percentile(v,2))/max(np.percentile(v,98)-np.percentile(v,2),.01); t[h]=.56+.34*np.clip(lit,0,1)
    if m=='telebass':
        n=np.asarray(S(t).filter(ImageFilter.MaxFilter(9)).filter(ImageFilter.MinFilter(7)).filter(ImageFilter.GaussianBlur(3)))/255.; r=B(215,80,243,172); g=np.random.default_rng(2).normal(0,.012,(1,28,1)); t[r]=n[r]+g
        p=stock('precision01','paint','ffffff'); c=B(206,56,219,104); d=np.clip(p[c].mean(2)/(np.asarray(S(p).filter(ImageFilter.MaxFilter(9)))[c].mean(2)/255.)*1.15,0,1)[...,None]; t[B(219,92,232,140)]*=d
    if m=='mb4': t[B(214,130,246,166)]=np.asarray(S(t).filter(ImageFilter.MinFilter(9)).filter(ImageFilter.MaxFilter(5)))[B(214,130,246,166)]/255.
    return np.clip(t,0,1).astype('f4')
def strings(m):
    """The model's own strings in its body's space: RB2 keeps them in the world's, the body's world matrix brings them back"""
    q=main(m); R=q.world[:9].reshape(3,3); V=[];F=[];k=0
    for n,x in meshes(m).items():
        if 'strings' in n: V.append((x.v['p']-q.world[9:])@R.T); F.append(x.f.astype(int)+k); k+=len(x.v)
    return np.concatenate(V),np.concatenate(F)
