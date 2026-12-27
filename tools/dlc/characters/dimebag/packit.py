"""his highway and photos, and the pack"""
import os,sys,json,zipfile,struct,numpy as np
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); from who import *
import gh2; from PIL import Image,ImageOps,ImageFilter
W=WORK; O=PACK; ID=look.PREFIX
def bmp(im,like,bits):
    d=gh2.read(like); n=1<<bits; q=im.convert('RGB').quantize(n,method=Image.Quantize.MEDIANCUT,dither=Image.Dither.FLOYDSTEINBERG if bits==4 else Image.Dither.NONE); c=np.array((q.getpalette()+[0]*768)[:3*n],'u1').reshape(-1,3); a=np.array(q)
    if bits==8:
        z=c.copy()
        for k in range(0,256,32): z[k+8:k+16]=c[k+16:k+24]; z[k+16:k+24]=c[k+8:k+16]
        c=z; px=a.astype('u1').tobytes()
    else: px=(a[:,::2]|a[:,1::2]<<4).astype('u1').tobytes()
    b=d[:32]+np.c_[c,np.full(n,128,'u1')].tobytes()+px; assert len(b)==len(d); return b
# highway: night camouflage that joins at every edge, red through the middle as his beard is
r=np.random.default_rng(7); w,h=128,256
def cloud(s):
    f=np.fft.fft2(r.normal(size=(h,w))); y=np.fft.fftfreq(h)[:,None]*h; x=np.fft.fftfreq(w)[None]*w; g=np.fft.ifft2(f*np.exp(-((y/2)**2+x**2)/(2*s*s))).real; return (g-g.mean())/g.std()
im=np.zeros((h,w,3))+[34,38,26]
for col,s,t in(([58,62,38],3.2,.3),([44,32,22],3.,.6),([14,16,12],3.4,.7)): im[cloud(s)>t]=col
x=np.abs(np.arange(w)-63.5)/64; im=im*(1-.25*x[None,:,None]); im+=np.clip(1-np.abs(x-.5)/.03,0,1)[None,:,None]*np.array([70,6,8]); im+=r.normal(0,2.5,(h,w,1))
hw=Image.fromarray(np.clip(im,0,255).astype('u1')); hw.save(OUT+'highway.png'); open(O+'highway.bmp','wb').write(bmp(hw,'track/surfaces/gen/metal1_keep.bmp_ps2',8))
sheet=Image.new('RGB',(4*256+128,256)); sheet.paste(hw,(1024,0))
for i in range(4):
    g=ImageOps.autocontrast(Image.open(OUT+f'ph{i}.png').convert('L').resize((128,128),Image.LANCZOS),1); s=ImageOps.colorize(g,(0,0,0),(214,205,196),(98,90,82)); open(O+f'photo{i}.bmp','wb').write(bmp(s,f'ui/image/og/gen/photo_metal1{i}_keep.bmp_ps2',4)); sheet.paste(s.resize((256,256)),(256*i,0))
sheet.save(OUT+'photos.png')
j={'format':1,'id':ID,'name':'Dimebag Test Pack','version':'1.0','songs':[],'guitars':[],
 'characters':[{'id':'dimebag','name':'Dimebag','show_as':'character','description':'Red beard, camo shorts, and a squeal you can hear from Texas.','base_character':'classic','portrait':'characters/dimebag1/portrait.bmp','outfits':[{'id':'dimebag1','name':'CUT-OFFS','files':'characters/dimebag1'}]}]}
os.makedirs(W+'disc/DLC',exist_ok=True); out=W+'disc/DLC/dimebag.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
    z.writestr('pack.json',json.dumps(j,indent=2))
    for f in sorted(os.listdir(O)):
        if not f.startswith('moves'): z.write(O+f,'characters/dimebag1/'+f)
print(out,os.path.getsize(out)>>10,'KB',zipfile.ZipFile(out).namelist())
