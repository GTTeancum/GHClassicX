"""What neochar.py made of them, before they are in the game: neoshow.py <picture> <who> ...: front, back and the head, each"""
import sys,pickle,numpy as np
import neochar as nc
from PIL import Image
l=np.array([-.45,.5,.74]); l/=np.linalg.norm(l); W,H=400,800; who=sys.argv[2:]; o=Image.new('RGB',(3*W,H*len(who)))
for r,w in enumerate(who):
    pages,head=pickle.load(open(nc.T+f'neo_{w}.pkl','rb')); L,P=nc.seen(pages)
    for c,(at,span,yaw) in enumerate((((0,.98,0),2.08,-18),((0,.98,0),2.08,160),((0,head[2]+.03,0),.62,-22))):
        a,n,d,_=nc.look(L,P,W,H,np.array(at,float),span,yaw); g=np.linspace(.3,.16,H)[:,None,None]; i=np.where(d[...,None]<-1e8,g,np.clip(a*(.62+.62*np.clip(n@l,0,1))[...,None]*1.35,0,1)); o.paste(Image.fromarray((i*255).astype('u1')),(c*W,r*H))
o.save(sys.argv[1]); print(o.size)
