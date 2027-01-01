"""Every guitar and bass of the test pack: which model, which paint, what it is called, and how it is fitted to GH2's hands.
guitars.py <pack> [part of an id ...] makes them, several at once; pack.py lists them."""
import os,sys; HERE=os.path.dirname(os.path.abspath(__file__)); sys.path[:0]=[HERE,HERE+'/painters']
import contextlib,io,struct,numpy as np
from types import SimpleNamespace as NS
import milo,m28,rbg,gh2,fenders as F
from fenders import S,base,BASE,body,twelve,tex,mat
SCALE=1.12
# Where GH2 has the nut of its guitars and its basses, from the player's own place for them: out from the body, across the neck, along it.
NUT={'guitar':(2.9,.25,30.8),'bass':(2.6,.25,35.0)}
STRAT=['strat_red','strat_blue','strat_black','strat_burst','strat_ash']; TELE=['tele_butter','tele_red','tele_green','tele_burst','tele_ash']
ADDS_TO=('explorer','lespaul') # GH2's own guitars: these finishes go into them, and one with a name of GH2's takes that one's place
REPLACES=('exp_ebony','exp_nat','exp_sun','exp_white','exp_swirl')
def of_gh2(j): # a pack's list of guitars, told so
    for g in j:
        if g['id'] in ADDS_TO: g['adds_to']=g['id']
        for f in g['finishes']:
            if f['id'] in REPLACES: f['replaces']=f['id']
    return j
def listed():
    """id, type, name, about, [(finish's id, name, how it is made)]"""
    import rbany,hhtele,lp3,ml79,explorer,rick330,westone,snakebyte,strat as st_,tele as te_,cloud,clementine
    strats=lambda want:[(k,v[0],('strat',k)) for k,v in st_.FINISH.items() if want(k)]
    old=lambda ks:[(k,F.FINISHES[k][4],('old',k)) for k in ks]
    def plain(mod,name,pre,as_): return [(as_+k[len(pre):],v[0],(name,k)) for k,v in mod.FINISH.items() if k.startswith(pre)]
    o=[('strat','guitar','Fender Stratocaster','Contoured body, three pickups and a sound that has been on records since 1954.',plain(st_,'strat','sc_','strat_')),
       ('strath','guitar','Fender Stratocaster HSS','A Strat with a humbucker at the bridge, for when a single coil will not do.',plain(st_,'strat','hss_','strath_')),
       ('tele','guitar','Fender Telecaster','The first solid body electric to sell by the thousand: two pickups, one slab of ash, plenty of twang.',plain(te_,'tele','std_','tele_')),
       ('teleh','guitar','Fender Telecaster HH','The old slab with a pair of humbuckers: less twang, more teeth.',plain(te_,'tele','hh_','teleh_')),
       ('zilla','guitar','Godzilla Telecaster','A monster on the body and a city on the neck. The city loses.',[('zilla_paisley','Black Paisley',('tele','zilla'))]),
       ('srv','guitar',"SRV's Stratocaster",'Played until the paint gave up, then played some more.',[('srv_worn','Worn Sunburst',('strats2','srv_sss'))]),
       ('frank','guitar','Frankenstrat','Built from spare parts, bicycle paint and tape. It changed everything.',[('frank_red','Red, White and Black',('frank','frank')),('frank_yellow','Black and Yellow',('frank','yellow')),('frank_white','White and Black',('frank','white'))]),
       ('dean','guitar','Dean From Hell','Lightning on a Dean ML, won, sold, given back and never put down again.',[('dean_bolt','Lightning',('dean','dean'))]),
       ('stanley','guitar',"Paul Stanley's Iceman",'One hooked horn, all the attitude. You wanted the best.',[('stanley_black','Black, White Binding',('ps10','black')),('stanley_studs','Studded',('ps10','studs'))]),
       ('star','guitar',"Paul Stanley's Star",'A star for a star, built in 1980 and covered in crystals.',[('star_crystal','Crystal',('carrstar','crystal'))]),
       ('redspecial','guitar',"Brian May's Red Special",'Built by a teenager and his dad from an old fireplace. Then it played stadiums.',[('redspecial_red','Mahogany Red',('redspecial','red'))]),
       ('lpcoil','guitar','Gibson Les Paul Triple Shot','Why stop at two humbuckers? Three of them, coils bare.',[('lp'+k,v[0],('lp3',k)) for k,v in lp3.FINISH.items() if k.startswith('coil')]),
       ('lpcap','guitar','Gibson Les Paul Triple Crown','Three humbuckers under polished metal, some chrome, some gold.',[('lp'+k,v[0],('lp3',k)) for k,v in lp3.FINISH.items() if k.startswith('cap')]),
       ('ml','guitar','Dean ML','Three points, a winged V and room for your elbow.',[('ml_'+k,v[0],('ml79',k)) for k,v in ml79.FINISH.items()]),
       ('explorer','guitar','Gibson Explorer','',[(k,v[0],('explorer',k)) for k,v in explorer.FINISH.items()]),
       ('rick330','guitar','Rickenbacker 330/12','Twelve strings, one very recognisable jangle.',[('rick_'+k,v[0],('rick330',k)) for k,v in rick330.FINISH.items()]),
       ('westone','guitar','Electra-Westone X189','Two humbuckers, a single coil and a name change halfway through 1984.',[('westone_'+k,v[0],('westone',k)) for k,v in westone.FINISH.items()]),
       ('snakebyte','guitar','ESP Snakebyte',"James Hetfield's own drawing, sharpened and plugged in.",[('snake_'+k,v[0],('snakebyte',k)) for k,v in snakebyte.FINISH.items()]),
       ('homeless','guitar','Arm the Homeless','Built from parts, rebuilt from better parts, and never once in standard issue.',strats(lambda k:k=='homeless')),
       ('monterey','guitar','Monterey Stratocaster','Hand painted for one night in June of 1967.',strats(lambda k:k=='monterey')),
       ('rocky','guitar','Rocky','A 1961 Stratocaster, a pot of day-glo paint and a Beatle with a free afternoon.',strats(lambda k:k=='rocky')),
       ('bluestrat','guitar',"Billie Joe Armstrong's Blue",'A birthday present at eleven. Still on the road.',strats(lambda k:k.startswith('blue'))),
       ('hmstrat','guitar','Heavy Metal Stratocaster','Built in 1988 for people who found the old one too polite.',strats(lambda k:k.startswith('hm_'))),
       ('cloud','guitar','Cloud','A scroll, a symbol and a whole lot of purple rain.',[('cloud_'+k,v[0],('cloud',k)) for k,v in cloud.FINISH.items()]),
       ('paisley','guitar',"Brad Paisley's Telecaster",'Flowers on the guard, gravel in the twang.',[('paisley_'+k,te_.FINISH[k][0],('tele',k)) for k in('silver','black','esquire','lost','pink')]),
       ('clementine','guitar','Clementine','Roadie tested. Demon approved.',[('clem_'+k,v[0],('clementine',k)) for k,v in clementine.FINISH.items()]),
       ('lespaul','guitar','Les Paul','',[('lp_woden',lp3.FINISH['two_woden'][0],('lp3','two_woden'))])]
    about={'falcon':'Big, bright and dressed for the occasion.','5120':'A hollow body with twang to spare.','jaguar01':'Short scale, chrome everywhere, made for the surf.','kingv03':'All points. Handle with care.',
     'precision01':'The bass on more records than any other.','precision02':'Block markers and a matching head, loud as it looks.','precision04':'Where the electric bass began.','precision05':'The workhorse, ready for the road.',
     'jazz01':'Slim neck, two pickups, all growl.','jazz02':'Bright, tight and made to be slapped.','jazz03':'Two octaves of neck and the wood to match.','mustang01':'Small bass, big punch.','jaguarbass':'More switches than you will ever need.',
     'telebass':'The first bass, back for another go.','doublebass':'One neck was never going to be enough.','mb4':'Modern, metallic and mean.','falconbass':'The White Falcon, an octave down.','g6073':'Hollow, warm and older than your amp.',
     'kelly04':'Sharp at both ends.','c20bass':'Straight to the point, for concerts at full volume.'}
    for m,(name,_,fs) in rbany.L.items():
        k={'5120':'g5120','jaguar01':'jaguar','kingv03':'kingv','precision01':'pbass62','precision02':'pbassbb','precision04':'pbass51','precision05':'pbass','jazz01':'jbass62','jazz02':'jbass75','jazz03':'jbass24','mustang01':'mustang','kelly04':'kelly'}.get(m,m)
        o.append((k,'guitar' if m in('falcon','5120','jaguar01','kingv03') else 'bass',name,about[m],[(f'{k}_{i+1}',w,('rb2',m,i)) for i,(_,_,_,w) in enumerate(fs)]))
    return o
HELD=('strat','strath','tele','teleh','zilla','westone','snakebyte','homeless','monterey','rocky','bluestrat','hmstrat','cloud','paisley','clementine') # in the workshop's pack only, until they are let into the others
def of_pack(pack): return [g for g in listed() if (g[0] in HELD)==(pack=='workshop')]
def in_pack(pack):
    """All of them as that pack's pack.json lists them"""
    return of_gh2([{'id':k,'type':t,'name':n,'description':d,'finishes':[{'id':f,'name':w,'description':w+' finish.','model':f'guitars/{f}.milo','material':f'{pack}_{f}.mat'} for f,w,_ in fs]} for k,t,n,d,fs in of_pack(pack)])
def jobs(pack,want=()): return [(f'{pack}_{k}',how,kind,S+f'pack/guitars/{k}.milo') for _,kind,_,_,fs in of_pack(pack) for k,_,how in fs if not want or any(w in k for w in want)]
def own_strings(m):
    """The strings a Rock Band 2 model has, in its body's space, as (places, normals, pictures, triangles)"""
    import rbany,customs
    if m in rbany.L: q=rbany.main(m); M=[x for n,x in rbany.meshes(m).items() if 'strings' in n]
    else:
        x=milo.parse(open(rbg.B+f'{m}/gen/{m}_resource.milo_wii','rb').read()); q=customs.model(m); M=[rbg.mesh(b) for (c,n),b in zip(x.entries,x.bodies) if c=='Mesh' and 'strings' in n]
    R=q.world[:9].reshape(3,3); P=[];N=[];U=[];T=[];k=0
    for x in M: # they are kept in the world's space, not the body's
        P.append((x.v['p']-q.world[9:])@R.T); N.append(x.v['n']@R.T); U.append(x.v['uv']); T.append(x.f.astype(int)+k); k+=len(x.v)
    P,N,U,T=map(np.concatenate,(P,N,U,T))
    # Rock Band's picture has its strings side by side, GH2's one over the other: each takes GH2's second string and the clear beside it.
    u=U[T][...,0]; lo,hi=u.min(1,keepdims=True),u.max(1,keepdims=True); assert (hi-lo).min()>.08
    uv=np.stack([U[T][...,1],.135+(u-lo)/(hi-lo)*.195],-1); key=np.concatenate([P[T],N[T],uv],-1).reshape(-1,8).round(4)
    v,inv=np.unique(key,axis=0,return_inverse=True); return v[:,:3],v[:,3:6],v[:,6:],inv.reshape(-1,3)
def drawn_strings(lines): # strings given as lines: a flat strip each
    P=[];U=[];T=[]
    for a,b,w,*pair in lines: # a pair is one strip with two strings of the picture: twelve strips of their own run together on a TV
        a,b=np.array(a,'f4'),np.array(b,'f4'); d=b-a; s=np.cross(d,(0,1,0)); s*=(.13 if pair else .115)/np.linalg.norm(s); k=len(P)
        P+=[a-s,a+s,b+s,b-s]; v0,v1=(0,.29) if pair else (.135,.33); U+=[(0,v0),(0,v1),(np.linalg.norm(d)/4,v1),(np.linalg.norm(d)/4,v0)]
        T+=[(k,k+1,k+2),(k,k+2,k+3)] if np.cross(P[k+1]-P[k],P[k+2]-P[k])[1]>0 else [(k,k+2,k+1),(k,k+3,k+2)]
    P=np.array(P,'f4'); return P,np.tile([0.,1,0],(len(P),1)),np.array(U),np.array(T)
def made(how):
    """places, normals, picture places, triangles, picture, strings"""
    kind,what=how[:2]
    with contextlib.redirect_stdout(io.StringIO()):
        if kind=='old':
            import customs; m,f,a,b,_=F.FINISHES[what]; q=customs.model(m); pic=F.painted(m,f,a,b); s=own_strings(m)
        elif kind=='rb2':
            import rbany; q=rbany.main(what); pic=rbany.finish(what,how[2]); s=own_strings(what)
        elif kind=='ps10': import ps10; q=ps10.model(what); pic=ps10.paint(what); s=drawn_strings(ps10.strings())
        elif kind in('carrstar','redspecial'): mod=__import__(kind); q=mod.model(); pic=mod.paint(); s=drawn_strings(mod.strings())
        elif kind in('explorer','rick330','westone','snakebyte','strat','tele','cloud','clementine'): import importlib; mod=importlib.import_module(kind); q=mod.model(what); pic=mod.paint(what); s=drawn_strings(mod.strings(what) if mod.strings.__code__.co_argcount else mod.strings())
        elif kind=='ml79': import ml79; q=ml79.model(what); pic=ml79.paint(what); s=drawn_strings(ml79.strings())
        elif kind=='lp3': import lp3; q=lp3.model(what); pic=lp3.paint(what); s=drawn_strings(lp3.strings())
        elif kind=='dean': import dean; q=dean.model(); pic=dean.paint(); s=drawn_strings(dean.strings())
        else:
            mod=__import__(kind); q,pic=mod.paint(what); s=own_strings('telecaster04' if kind=='hhtele' else 'stratocaster02' if what.endswith('hss') else 'stratocaster01')
    p,n,s0,s1=q.v['p'].copy(),q.v['n'].copy(),s[0].copy(),s[1].copy()
    if kind=='rb2' and rbany.L[what][1]: # modelled with its back to us
        for a in(p,n,s0,s1): a[:,:2]*=-1
    # The neck it is played by: its strings' last long run ends at the nut. That comes to one place on them all.
    use=s0[s0[:,0]>-28.2] if what=='doublebass' else s0; z=np.unique(use[:,2].round(1)); i=[j for j in range(1,len(z)) if z[j]-z[j-1]>9][-1]; at=use[np.abs(use[:,2]-z[i])<.15]
    nut=np.array([(at[:,0].min()+at[:,0].max())/2,at[:,1].mean(),z[i]]); return p-nut,n,q.v['uv'],np.asarray(q.f).astype(int),pic,(s0-nut,s1,s[2],s[3])
BASS=milo.parse(gh2.read('char/og/guitars/gen/bass_sg_mahog.milo_ps2')); hands={n:b for (c,n),b in zip(BASS.entries,BASS.bodies) if c=='Trans' and n!='bone_pelvis.mesh'}
def scene(name,how,kind,out):
    p,n,uv,f,pic,(sp,sn,su,sf)=made(how); g=m28.read(base['guitar.mesh']); fire0=m28.read(base['guitar_fire.mesh'])
    p=p*SCALE; sp=sp*SCALE; v=twelve(p,n,uv); sv=twelve(sp,sn,su); T=np.array(NUT[kind],'f4')
    # star power's fire: what of the body faces the crowd, a little before it, its picture laid flat over it
    t=p[f]; mean=n[f].mean(1); body_=t[...,2].max(1)<-14.4*(1 if kind=='guitar' else 1.25); y=t[body_][...,1]; most=lambda up:np.where((mean[:,1]>up)&body_&(t[...,1].mean(1)>(y.min()+y.max())/2))[0]; front=most(.8); front=front if len(front)>=20 else most(.5)
    ids,inv=np.unique(f[front],return_inverse=True); ff=inv.reshape(-1,3); q=p[ids].copy(); q[:,1]=q[:,1].max()+.12
    A=np.c_[fire0.verts[:,[0,2]],np.ones(len(fire0.verts))]; k,*_=np.linalg.lstsq(A,fire0.verts[:,10:],rcond=None)
    lo,hi=q[:,[0,2]].min(0),q[:,[0,2]].max(0); f0,f1=fire0.verts[:,[0,2]].min(0),fire0.verts[:,[0,2]].max(0)
    fv=twelve(q,np.tile([0,1,0],(len(q),1)),np.c_[(q[:,[0,2]]-lo)/(hi-lo)*(f1-f0)+f0,np.ones(len(q))]@k)
    # its shadow: the body with near verts as one
    u,first,inv=np.unique(np.round(p/1.3).astype(int),axis=0,return_index=True,return_inverse=True); inv=inv.reshape(-1); sh=inv[f]
    sh=sh[(sh[:,0]!=sh[:,1])&(sh[:,1]!=sh[:,2])&(sh[:,0]!=sh[:,2])]; sh=sh[np.unique(np.sort(sh,1),axis=0,return_index=True)[1]]; shv=v[first].copy()
    # The menu hangs a guitar by its own origin: GH2's is by the bridge. A long one's is moved, so that its middle hangs where the SG's does.
    R=np.array([0,-1,0,1,0,0,0,0,1],'f4'); hang=g.local[9:].copy(); hang[2]+=T[2]+(p[:,2].min()+p[:,2].max())/2-16; d=(T-hang)@R.reshape(3,3).T
    for a in(v,sv,fv,shv): a[:,:3]+=d
    local=np.r_[R,hang].astype('f4'); I=np.array([1,0,0,0,1,0,0,0,1,0,0,0],'f4'); own=name+'.mat'
    o=milo.Dir(); o.version=24; o.cls=BASE.cls; o.name=name; o.hash=BASE.hash; o.root=BASE.root; o.entries=[]; o.bodies=[]
    add=lambda c,n,b:(o.entries.append((c,n)),o.bodies.append(b))
    new={'guitar.mesh':body(g,v,f,own,local,'bone_pos_guitar.mesh',own='guitar.mesh'),
     'guitar_strings.mesh':body(m28.read(base['guitar_strings.mesh']),sv,sf,'guitar_strings.mat',I,'guitar.mesh',own='guitar_strings.mesh'),
     'guitar_fire.mesh':body(fire0,fv,ff,own,I,'guitar.mesh',show=0,own='guitar_fire.mesh'),
     'shadow_guitar.mesh':body(m28.read(base['shadow_guitar.mesh']),shv,sh,'shadow.mat',local,'bone_pos_guitar.mesh',own='shadow_guitar.mesh')}
    if kind=='bass': new.update({k:b for k,b in hands.items() if k in base})
    add('Tex',name+'.tex',tex(name+'.tex',np.clip(pic,0,1)))
    for (c,n_),b in zip(BASE.entries,BASE.bodies):
        if n_ not in('sg_platinum.tex','sg_cherry.tex','guitar_strings.tex','guitar_sg_cherry.mat','guitar_sg_platinum.mat'): add(c,n_,new.get(n_,b))
    add('Mat',own,mat('guitar_sg_cherry.mat',name+'.tex','guitar_sg_platinum_1.mat')); b=milo.write(o); open(out,'wb').write(b); w=v[:,:3]@R.reshape(3,3)+local[9:]
    return f'{name} {len(b)>>10} KB, body {len(f)} strings {len(sf)} fire {len(ff)} shadow {len(sh)}, picture {pic.shape[0]}, on the player z {w[:,2].min():.1f} to {w[:,2].max():.1f}, out {w[:,0].min():.1f} to {w[:,0].max():.1f}, across {w[:,1].min():.1f} to {w[:,1].max():.1f}'
def job(a): return scene(*a)
if __name__=='__main__':
    import multiprocessing as mp
    pack=sys.argv[1]; want=sys.argv[2:]; os.makedirs(S+'pack/guitars',exist_ok=True)
    with mp.Pool(8) as p:
        for l in p.imap(job,jobs(pack,want),chunksize=1): print(l,flush=True)
