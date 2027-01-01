"""The guitars guitars.py made, as packs: guitarpack.py <workshop|icons|stanley|testpack> <out.zip>
guitarpack.py <pack> says which of them are its own, for guitars.py."""
import os,sys,json,zipfile,importlib
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; sys.path[:0]=[HERE,HERE+'painters']
from guitars import listed,of_gh2,HELD
ICONS=('star','redspecial','lpcoil','lpcap','ml','explorer','rick330','lespaul')
OF={'workshop':('Guitar Workshop','1.2',lambda k:k in HELD),'icons':('Guitar Icons Test Pack','1.0',lambda k:k in ICONS),'stanley':('Paul Stanley Test Pack','1.0',lambda k:k=='stanley'),
 'testpack':('DLC Test Pack','1.0',lambda k:k not in HELD and k not in ICONS and k!='stanley')} # the last are Rock Band 2's
SAID={'star_crystal':'Rows of cut crystal in a black edge.','redspecial_red':'Fireplace mahogany, white edge, home-made everything.','stanley_black':'Black gloss, white binding and a line of shell.','stanley_studs':'Covered in crystals. Bring sunglasses.',
 'frank_yellow':'Bumblebee stripes, second album loud.','frank_white':'Before the red. Where it all erupted.'}
def about(k,name,how):
    """what a finish says of itself: its painter's own words, where it has any"""
    if k in SAID: return SAID[k]
    F=getattr(importlib.import_module(how[0]),'FINISH',{}) if how[0] not in('old','rb2') else {}
    f=F.get(how[1]) if isinstance(F,dict) else None
    return f[1] if f and isinstance(f[1],str) else name+' finish.'
def guitars(pack): return [g for g in listed() if OF[pack][2](g[0])]
if __name__=='__main__':
    pack=sys.argv[1]; G=guitars(pack)
    if len(sys.argv)<3: print(*[f for *_,fs in G for f,_,_ in fs]); sys.exit()
    name,version,_=OF[pack]; j=dict(format=1,id=pack,name=name,version=version,songs=[],characters=[],guitars=of_gh2([dict(id=k,type=t,name=n,description=d,finishes=[dict(id=f,name=w,description=about(f,w,how),model=f'guitars/{f}.milo',material=f'{pack}_{f}.mat') for f,w,how in fs]) for k,t,n,d,fs in G]))
    F=[f['id'] for g in j['guitars'] for f in g['finishes']]; assert len(set(F))==len(F); gone=[f for f in F if not os.path.exists(f'{WORK}pack/guitars/{f}.milo')]; assert not gone,('not made yet',gone); out=sys.argv[2]; os.makedirs(os.path.dirname(os.path.abspath(out)),exist_ok=True)
    with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
        z.writestr('pack.json',json.dumps(j,indent=2)+'\n')
        for f in F: z.write(f'{WORK}pack/guitars/{f}.milo',f'guitars/{f}.milo')
    print(out,os.path.getsize(out)>>10,'KB',len(G),'guitars',len(F),'finishes')
