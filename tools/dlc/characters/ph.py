"""his four portraits, posed as he plays: ph0..3.pkl for sheet.py"""
from back import *
import retarget
d=open(PACK+'model.milo','rb').read(); y=milo.parse(retarget.moves('classic',d)['main']); body=dict(zip([n for _,n in y.entries],y.bodies))
def at(s,n): # head to the middle
    q=np.concatenate([p['p'] for p in s if 'head_skin' in p['name']]).mean(0); return ('',[dict(p,p=p['p']-q+[0,0,68]) for p in s])
S=[at(load(d)[0],0)]+[at(load(d,clips.read(body[n]),f)[0],0) for n,f in(('extreme_medium_02',20),('stand_medium_04',20),('stand_fast_03',80))]
for i,v in enumerate((25,0,-35,15)): pickle.dump([S[i]],open(OUT+f'ph{i}.pkl','wb'))
