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
# highway: his shirt's paisley dark on black, a silver disc down each side
import pickle
r=np.random.default_rng(7); w,h=128,256; t=pickle.load(open(OUT+'char.pkl','rb'))[1]['torso'][...,:3]
ns={'np':np,'math':__import__('math'),'ImageDraw':__import__('PIL.ImageDraw',fromlist=['x'])}; src=open(OWN+'extra.py').read(); exec(src[src.index('def concho'):src.index('rr=np.random')].replace('Image.new','Image_.new').replace('Image.LANCZOS','Image_.LANCZOS'),dict(ns,Image_=Image),ns); src=open(OWN+'paisley.py').read(); f=src[src.index('def drop('):src.index('for _ in range(9000)')]
k=4; pat=Image.new('RGB',(w*k,h*k),(20,4,8)); g=dict(math=ns['math'],np=np,d=ns['ImageDraw'].Draw(pat)); exec(f,g); pts=[]
def far(x,y,q): return all(min(abs(x-a),w*k-abs(x-a))**2+min(abs(y-b),h*k-abs(y-b))**2>(q*k)**2 for a,b in pts)
for _ in range(5000):
    x,y=r.uniform(0,w*k),r.uniform(0,h*k)
    if far(x,y,23):
        pts.append((x,y)); an=r.uniform(0,6.28)
        for X in(-w*k,0,w*k):
            for Y in(-h*k,0,h*k): g['drop'](x+X,y+Y,13*k,an,[(104,74,30),(24,6,14),(92,16,24)])
im=np.asarray(pat.resize((w,h),Image.LANCZOS)).astype(float); im+=r.normal(0,2,(h,w,1)); hw_=Image.fromarray(np.clip(im,0,255).astype('u1')).convert('RGBA'); c=ns['concho'](18)
for y in range(0,256,32):
    for x in(0,110): hw_.alpha_composite(c,(x,y+7))
im=np.asarray(hw_.convert('RGB')).astype(float)
hw=Image.fromarray(np.clip(im,0,255).astype('u1')); hw.save(OUT+'highway.png'); open(O+'highway.bmp','wb').write(bmp(hw,'track/surfaces/gen/metal1_keep.bmp_ps2',8))
sheet=Image.new('RGB',(4*256+128,256)); sheet.paste(hw,(1024,0))
for i in range(4):
    g=ImageOps.autocontrast(Image.open(OUT+f'ph{i}.png').convert('L').resize((128,128),Image.LANCZOS),1); s=ImageOps.colorize(g,(0,0,0),(214,205,196),(98,90,82)); open(O+f'photo{i}.bmp','wb').write(bmp(s,f'ui/image/og/gen/photo_metal1{i}_keep.bmp_ps2',4)); sheet.paste(s.resize((256,256)),(256*i,0))
sheet.save(OUT+'photos.png')
j={'format':1,'id':'srv','name':'Stevie Ray Test Pack','version':'1.0','songs':[],'guitars':[],
 'characters':[{'id':'stevie','name':'Stevie Ray','show_as':'character','description':'Black hat, silver conchos, and strings like bridge cable. Brings the Texas flood with him.','moves':'own','donor':'classic','portrait':'characters/stevie1/portrait.bmp','outfits':[{'id':'stevie1','name':'TEXAS FLOOD','files':'characters/stevie1'}]}]}
os.makedirs(W+'disc/DLC',exist_ok=True); out=W+'disc/DLC/stevie.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
    z.writestr('pack.json',json.dumps(j,indent=2))
    for f in sorted(os.listdir(O)): z.write(O+f,'characters/stevie1/'+f)
print(out,os.path.getsize(out)>>10,'KB',zipfile.ZipFile(out).namelist())
