"""How a character of a pack stands in the moves the game fits to it, beside the base character: feet, hands and neck, over every move"""
import sys; from fit import *
import retarget,clips
from opened import opened
def table(base,model):
    F=lambda k:f'bone_{k}.mesh'; A=rig.bones(opened(gh2.read(f'char/{base}/og/gen/{base}.milo_ps2',own=True))); C=rig.bones(opened(model)); new=retarget.moves(base,model); R={k:[] for k in('base','own')}; slide=[]
    old=milo.parse(gh2.read(f'char/{base}/anims/gen/{base}_main.milo_ps2',own=True)); fit_=milo.parse(new['main'])
    for (c,n),p,q in zip(old.entries,old.bodies,fit_.bodies):
        if c!='CharClipSamples': continue
        a,b=clips.read(p),clips.read(q); m=a.sets[0].n
        for i in range(0,m,10):
            P,Q=clips.pose(A,a,i),clips.pose(C,b,i)
            for key,B,W in(('base',A,P),('own',C,Q)):
                ank=B[F('L-ankle')][2][3][2]; r=[min(W[F(s+'-ankle')][3][2] for s in 'LR')-ank]
                for s,h in(('L','fret'),('R','strum')): G=W[F(h)]; sh=W[F(s+'-upperArm')][3]; r+=[np.linalg.norm(W[F(s+'-hand')][3]-G[3])]
                arm=np.linalg.norm(B[F('L-foreArm')][1][3])+np.linalg.norm(B[F('L-hand')][1][3])
                for h,s in(('fret_hand','L'),('strum_hand','R')): r+=[np.linalg.norm(W[F(h)][3]-W[F(s+'-upperArm')][3])/arm]
                R[key].append(r)
    for k in R:
        q=np.array(R[k]); print(f'{k:5} {len(q)} poses | lower foot off the floor: middle {np.median(q[:,0]):.2f}, lowest {q[:,0].min():.2f} | hand to guitar L {np.median(q[:,1]):.1f} R {np.median(q[:,2]):.1f} | arm stretched to its place on the guitar: L {np.median(q[:,3]):.2f} most {np.percentile(q[:,3],99):.2f}, R {np.median(q[:,4]):.2f} most {np.percentile(q[:,4],99):.2f}')
if __name__=='__main__': table(sys.argv[1] if len(sys.argv)>1 else 'classic',open(PACK+'model.milo','rb').read())
