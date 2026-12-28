import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import sys;T=WORK;sys.path.insert(0,HERE)
import numpy as np,gh2,struct;from PIL import Image
K=T+'gh3keep/images+'
def load(f,w,h):
    d=open(K+f,'rb').read(); n=len(d)-w*h
    if n==0x320: v=np.frombuffer(d[0xc0:0x2c0],'<u2').astype(int); p=np.stack([(v>>s&31)*255//31 for s in(0,5,10)],1)
    else: p=np.frombuffer(d[0xc0:0x4c0],'u1').reshape(-1,4)[:,:3].astype(int)
    p=p.copy()
    for k in range(0,256,32): q=p[k+8:k+16].copy(); p[k+8:k+16]=p[k+16:k+24]; p[k+16:k+24]=q
    return Image.fromarray(p[np.frombuffer(d[n:],'u1').reshape(h,w)].astype('u1'))
def bmp(im,donor,bits):
    """a GH2 .bmp_ps2 like the donor's, the donor's header kept"""
    d=gh2.read(donor); n=1<<bits; w=im.size[0]; q=im.convert('RGB').quantize(n,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.FLOYDSTEINBERG if bits==4 else Image.Dither.NONE); p=(q.getpalette()+[0]*768)[:3*n]; a=np.array(q)
    if bits==8:
        c=np.array(p,'u1').reshape(-1,3); c2=c.copy()
        if SWAP:
            for k in range(0,256,32): c2[k+8:k+16]=c[k+16:k+24]; c2[k+16:k+24]=c[k+8:k+16]
        p=c2.reshape(-1).tolist(); px=a.astype('u1').tobytes()
    else: px=(a[:,::2]|a[:,1::2]<<4).astype('u1').tobytes()
    b=d[:32]+b''.join(bytes(p[3*i:3*i+3])+b'\x80' for i in range(n))+px; assert len(b)==len(d),(len(b),len(d)); return b
SWAP=0
CROPS={'1':((60,0,256,196),(100,40,228,168),(20,0,256,236),(110,70,200,160)),'2':((70,50,256,236),(98,50,214,166),(20,20,256,256),(126,62,196,132))}
def make(out,which='1'):
    from PIL import ImageOps
    global SWAP; SWAP=1; up=lambda f:load(f,256,256).transpose(Image.FLIP_TOP_BOTTOM)
    open(out+'highway.bmp','wb').write(bmp(up('highway+highway_midori_fm_01.img.ps2').resize((128,256),Image.LANCZOS),'track/surfaces/gen/alterna1_keep.bmp_ps2',8))
    p=up(f'magphotos+photo_midori_{which}.img.ps2')
    for i,box in enumerate(CROPS[which]):
        g=ImageOps.autocontrast(p.crop(box).resize((128,128),Image.LANCZOS).convert('L'),1); s=ImageOps.colorize(g,(0,0,0),(214,205,196),(98,90,82)); open(out+f'photo{i}.bmp','wb').write(bmp(s,f'ui/image/og/gen/photo_alterna1{i}_keep.bmp_ps2',4))
if __name__=='__main__': [make(T+f'pack/characters/midori{k}/',k) for k in '12' if os.path.isdir(T+f'pack/characters/midori{k}')]
