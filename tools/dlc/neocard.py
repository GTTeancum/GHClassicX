"""The cards of neochar.py's four for the menus' column of portraits, inked from their own heads on the paper of GH2's "not yet" card, as gh3card.py's are.
neocard.py <who> [picture to look at], after neochar.py"""
import os,sys,pickle,numpy as np
import neochar as nc,gh2,milo
from PIL import Image,ImageFilter
from scipy.ndimage import gaussian_filter as G,binary_dilation as grow,label
who=sys.argv[1]; pages,head=pickle.load(open(nc.T+f'neo_{who}.pkl','rb')); L,P=nc.seen(pages)
HAIR={0xfe712f66,0x0bf83fe3,0x25e1c15f,0x5ca1b,0x6bc41929,0x77f2365c}; SKIN={0x85993e76,0xeb853fa1,0xda38fa47,0xced973e1,0xee112c22,0xba0ff5a4,*nc.SKIN[who]}; EYES={0x1206c862,0x4c1f63d3,0x64690572}
#       where the middle is, up and across from the head; how much is seen; turned, nodded, leaned
VIEW={'clivewt':(.045,.01,.46,-24,2,4),'clivem':(.045,-.01,.46,26,2,-5),'caseym':(.045,.005,.42,-26,2,5),'midoribh':(.075,.0,.56,20,2,-4)}[who]
H=1100; W=H*43//94; K=H/94; up,side,span,*turn=VIEW
alb,nor,dep,mat=nc.look(L,P,W,H,np.array([side,head[2]+up,0]),span,*turn); bg=dep<-1e8; lum=alb@[.3,.59,.11]; dep=dep*nc.S; hair=np.isin(mat,list(HAIR)); skin=np.isin(mat,list(SKIN)); eye=np.isin(mat,list(EYES)); rest=~bg&~hair&~skin&~eye
light=np.array([-.5,.55,.67]); light/=np.linalg.norm(light); lit=np.clip(nor@light,0,1)
def even(a,m,r): return G(np.where(m,a,0),r)/np.maximum(G(m.astype(float),r),1e-3) # a's mean round about, of m alone
step=np.where(bg,-40,dep); edge=(np.abs(step-np.roll(step,3,1))>.5)|(np.abs(step-np.roll(step,3,0))>.5); edge[:4]=edge[-4:]=False; edge[:,:4]=edge[:,-4:]=False; edge=grow(edge,iterations=max(1,int(K*.18)))
fine=(even(lum,hair,K*.10)-even(lum,hair,K*.9))/np.maximum(even(lum,hair,K*3),.03) # strands, by how far they are off what is round them
if who=='caseym': ink=hair&((fine<-.16)|(lit<.22)) # fair: the dark of it is drawn
else: ink=hair&~((fine>.16)&(lit>.45))
tone=lum/np.maximum(even(lum,skin,K*6),.05)*(.45+.75*lit); ink|=skin&(G(tone,K*.14)<(.50 if 'clive' in who else .54))
shade=np.isin(mat,[0x722809bc,0xefe85f40,0x6190d72c]); rest&=~shade; U=np.add.outer(np.arange(H)*.8,np.arange(W))%(K*9); ink|=shade&(G(lum,K*.12)<.52)&~((U<K*.7)|((U>K*1.5)&(U<K*1.9))) # dark glass, a gleam across it
ink|=eye&(lum/np.maximum(even(lum,eye,K*4),.05)<.85)
t=lum*(.5+.7*lit); mid=np.median(t[rest]) if rest.any() else 1; ink|=rest&(G(t,K*.14)<(.24 if who=='midoribh' else .11))
ink|=edge; ink=G(ink.astype(float),K*.15)>.5
lab,n=label(ink); size=np.bincount(lab.ravel()); ink&=size[lab]>K*K*.5; lab,n=label(~ink); size=np.bincount(lab.ravel()); ink|=size[lab]<K*K*.45 # specks
im=Image.fromarray((ink*255).astype('u1')); art=im.filter(ImageFilter.GaussianBlur(K*.22))
x=milo.parse(gh2.read('ui/gen/sel_character.milo_ps2')); q=next(b for (c,n),b in zip(x.entries,x.bodies) if n=='char_locked.tex')[-(32+64+64*128//2):]
top,inks,px=q[:32],np.frombuffer(q[32:96],'u1').reshape(16,4),np.frombuffer(q[96:],'u1'); a=inks[np.stack([px&15,px>>4],1).reshape(128,64)][...,3].astype(float)
a[16:110,10:53]=np.asarray(art.resize((43,94),Image.LANCZOS)).astype(float)*109/255
i=np.abs(a[...,None]-inks[:,3].astype(float)).argmin(-1).reshape(-1,2); o=top+inks.tobytes()+(i[:,0]|i[:,1]<<4).astype('u1').tobytes(); assert top[:2]==b'\1\4' and len(o)==4192; open(nc.T+f'pack_{nc.ID}/characters/{who}1/portrait.bmp','wb').write(o)
if len(sys.argv)>2:
    s=Image.new('L',(2*W+H//2,H),255); s.paste(Image.eval(im,lambda v:255-v),(0,0)); s.paste(Image.fromarray((255-np.minimum(a*2,255)).astype('u1')).resize((H//2,H),Image.LANCZOS),(W,0)); s.paste(Image.fromarray((np.where(bg,1,lum)*255).astype('u1')),(W+H//2,0)); s.resize((s.width//2,s.height//2)).save(sys.argv[2])
