"""Midori's own GH3 moves in the clip sets of Judy Nails; Judy's under her bones where GH3 has none (walking, turning)."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import sys;T=WORK;sys.path.insert(0,HERE)
import struct,numpy as np,ngc,gh2,milo,rig,clips,midori,math
from milo import ps,pu
P=T+'gh3keep/anims+band+guitarist+midori+'; clips.ANGLE=20.
MAIN={**{f'stand_medium_{a}':f'mido_a_med_idle{b}' for a,b in zip(('01','03','04','05','06'),('01','02','03','04','05'))},**{f'stand_fast_0{i+1}':f'mido_a_fst_idle{b}' for i,b in enumerate(('02','04','06','01','03'))},
 'stand_bad_01':'mido_a_bad_idle01','stand_bad_02':'mido_a_bad_idle02','idle_medium_01':'mido_a_slw_idle02','idle_medium_02':'mido_a_slw_idle04','idle_fast_01':'mido_a_slw_idle05','idle_fast_02':'mido_a_slw_idle01',
 **{f'extreme_medium_0{i+1}':'mido_a_med_'+b for i,b in enumerate(('solo01','solo02','solo03','solo04','special04','special02'))},**{f'extreme_fast_0{i+1}':'mido_a_fst_'+b for i,b in enumerate(('solo01','solo02','solo03','solo04','special02','special03','kick02'))},
 'special_01':'mido_a_med_special01','special_02':'mido_a_med_special03','special_03':'mido_a_fst_special01','band_jump':'mido_a_fst_jump02','multi_medium_01':'mido_a_med_break01','multi_medium_02':'mido_a_med_break02','multi_fast_01':'mido_a_fst_break01','multi_fast_02':'mido_a_fst_break02',
 'win_01':'midori_a_win1','win_02':'midori_a_win2','win_03':'midori_a_win3','win_final':'midori_a_win3','win_idle_1':'mido_a_slw_idle03','lose_01':'midori_a_loss1','lose_02':'midori_a_loss2','lose_03':'midori_a_loss3','lose_04':'midori_a_loss1','lose_idle_1':'mido_a_bad_idle02',
 'intro_01':'midori_a_intro2','intro_02':'midori_a_intro3','intro_03':'midori_a_intro_karate1'}
BEAT={'slw':48,'med':32,'fst':24.5} # sixtieths of a second in one of her beats
POS=['bone_facing.pos','bone_pelvis.pos','bone_pos_guitar.pos']
QUAT=sorted([f'bone_{s}-{b}.quat' for s in 'LR' for b in('ankle','clavicle','hand','thigh','upperArm')]+[f'bone_{b}.quat' for b in('head','neck','pelvis','pos_guitar','spine1','spine2','spine3')])
ROTZ=sorted([f'bone_{s}-{b}.rotz' for s in 'LR' for b in('foreArm','knee','toe')])+['bone_facing.rotz']
ALL=(POS,QUAT,ROTZ)
IX=midori.IX; A=midori.A; S=midori.S
def tracks(m,t):
    """every bone's world at the times t, frames x bones x 4 x 3"""
    n,up,pos,rot,_=m.rest; F=len(t); W=np.zeros((len(n),F,4,3))
    for i in range(len(n)):
        k=m.q[i]
        if k:
            a=np.array([x for x,_ in k],float); q=np.array([y for _,y in k]); 
            for j in range(1,len(q)):
                if q[j]@q[j-1]<0: q[j]=-q[j]
            v=np.stack([np.interp(t,a,q[:,c]) for c in range(4)],1); v/=np.linalg.norm(v,axis=1,keepdims=True)
        else: v=np.repeat(rot[i][None],F,0)
        x,y,z,w=v.T; R=np.stack([1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w),2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w),2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)],1).reshape(F,3,3)
        p=np.repeat(pos[i][None].astype(float),F,0)
        if m.t[i]: a=np.array([x for x,_ in m.t[i]],float); q=np.array([y for _,y in m.t[i]]); p=p+np.stack([np.interp(t,a,q[:,c]) for c in range(3)],1)
        if up[i]<0: W[i,:,:3]=R; W[i,:,3]=p
        else: U=W[up[i]]; W[i,:,:3]=R@U[:,:3]; W[i,:,3]=np.einsum('fi,fij->fj',p,U[:,:3])+U[:,3]
    W=W.transpose(1,0,2,3); return np.concatenate([W[:,:,:3]@A,W[:,:,3:]@A*S],2)
def whole(ms,long,N): # one after another
    out=[];t=np.linspace(0,long,N);a=0
    for i,m in enumerate(ms):
        e=a+(m.length); k=t[(t>=a)&((t<e)|(i==len(ms)-1))]-a; out.append(tracks(m,k)); a=e
    return np.concatenate(out)
def quat(m): # rows, to GH2's quat (clips.turn's inverse)
    t=np.trace(m)
    if t>0: s=math.sqrt(t+1)*2; q=[(m[1,2]-m[2,1])/s,(m[2,0]-m[0,2])/s,(m[0,1]-m[1,0])/s,s/4]
    else:
        i=int(np.argmax(np.diag(m))); j,k=(i+1)%3,(i+2)%3; s=math.sqrt(max(1+m[i,i]-m[j,j]-m[k,k],1e-12))*2; q=[0]*4; q[i]=s/4; q[j]=(m[i,j]+m[j,i])/s; q[k]=(m[i,k]+m[k,i])/s; q[3]=(m[j,k]-m[k,j])/s
    return np.array(q)/np.linalg.norm(q)
CYCLE=np.array([[0,1,0],[0,0,1],[1,0,0.]]) # a GH3 guitar's axes (along the neck, out, down) as GH2's
STRUM=np.array([3.36,.39,3.09]); PUSH=np.array([0.,0.,0.])
FALL={}
def reach(B,W,s,target):
    """arm s from its shoulder to a hand at the target (4 x 3): worlds of its three bones"""
    sh=rig.mul(B[f'bone_{s}-upperArm.mesh'][1],W[f'bone_{s}-clavicle.mesh'])[3]; a=np.linalg.norm(B[f'bone_{s}-foreArm.mesh'][1][3]); b=np.linalg.norm(B[f'bone_{s}-hand.mesh'][1][3]); d=target[3]-sh; L=np.linalg.norm(d); FALL.setdefault(s,[]).append(L-(a+b)); l=min(L,(a+b)*.995); u=d/L
    c=W['bone_spine3.mesh']; out=c[2]*(1 if s=='L' else -1); back=-c[1]; down=-c[0]; pole=down+.55*out+.35*back; pole-=u*(pole@u); pole/=np.linalg.norm(pole)
    h=(a*a-b*b+l*l)/(2*l); e=sh+u*h+pole*math.sqrt(max(a*a-h*h,0)); end=sh+u*l; x=(e-sh)/a; f=(end-e)/b; y=-(f-x*(f@x)); y/=max(np.linalg.norm(y),1e-9); z=np.cross(x,y); X=np.array([x,y,z]); fy=np.cross(z,f)
    return np.r_[X,[sh]],np.r_[[f,fy,z],[e]],np.r_[target[:3],[end]]
def make(old,file,B,hands,start=0.):
    c=clips.read(old); ms=[ngc.Move(open(P+(f if '+' in f else 'gh3_guit_'+f)+'.ska.ps2','rb').read(),midori.REST) for f in file.split()]; m=ms[0]
    for q in ms: q.length=q.long*60
    m.long=sum(q.long for q in ms); free=len(ms)>1; long=m.long*60; has=lambda q:'facing' not in q or any(q in s.ch for s in c.sets); POS,QUAT,ROTZ=([q for q in v if has(q)] for v in ALL); k=next((v for q,v in BEAT.items() if f'_{q}_' in file),32); beats=max(1,round(long/k)); N=max(2,round(long/2)+1)
    W3=tracks(m,np.linspace(0,long,N)) if not free else whole(ms,long,N); out={q:[] for q in POS+QUAT+ROTZ}; BI=midori.BIND; D={n:rig.mul(B[n][2],rig.inv(BI[i])) for n,i in midori.PAIR.items() if n in B}; g=IX['Bone_Guitar_Body']; low=[]
    for w in W3:
        W={n:rig.mul(D[n],w[i]) for n,i in midori.PAIR.items() if n in D}
        G=CYCLE@w[g][:3]; G=np.r_[G,[w[g][3]-STRUM@G+PUSH]]; W['bone_pos_guitar.mesh']=G
        for s,(b,o) in ({} if free else hands).items(): W[f'bone_{s}-upperArm.mesh'],W[f'bone_{s}-foreArm.mesh'],W[f'bone_{s}-hand.mesh']=reach(B,W,s,rig.mul(o,rig.mul(b,G)))
        for n in [f'bone_{s}-{b}.mesh' for s in 'LR' for b in('foreArm','knee')]: # hinges: what is below them makes up for the rest
            l=rig.mul(W[n],rig.inv(W[B[n][0]])); a=math.atan2(l[0,1]-l[1,0],l[0,0]+l[1,1]); W[n]=rig.mul(np.array([[math.cos(a),math.sin(a),0],[-math.sin(a),math.cos(a),0],[0,0,1],l[3]]),W[B[n][0]])
        low.append(min(W['bone_L-toe.mesh'][3][2],W['bone_R-toe.mesh'][3][2]))
        for q in out:
            n,h=q.rsplit('.',1); n+='.mesh'
            if 'facing' in q: v=np.zeros(3 if h=='pos' else 1)
            else:
                up=W.get(B[n][0]); l=rig.mul(W[n],rig.inv(up)) if up is not None else W[n]
                v=l[3] if h=='pos' else quat(l[:3]) if h=='quat' else np.array([math.atan2(l[0,1]-l[1,0],l[0,0]+l[1,1])])
            out[q].append(v)
    dead=[]; live=POS+QUAT+ROTZ; data=[]
    for q in live:
        v=np.array(out[q])
        if q.endswith('quat'):
            for i in range(1,N):
                if v[i]@v[i-1]<0: v[i]=-v[i]
            data.append(np.clip(np.round(v*32767),-32767,32767).astype('<i2'))
        elif q.endswith('rotz'): data.append(np.clip(np.round(v/clips.ANGLE*32767),-32767,32767).astype('<i2'))
        else: data.append(v.astype('<f4'))
    s0=b''.join(b''.join(d[i].tobytes() for d in data) for i in range(N)); one=c.sets[1]; keep=[q for q in one.ch if q not in live]+[q for q in c.sets[0].ch if q not in live and q not in one.ch]
    # fingers and the like, still, as the old clip begins
    order=lambda q:({'pos':0,'scale':1,'quat':2,'rotx':3,'roty':4,'rotz':5}[q.rsplit('.',1)[1]],q); keep.sort(key=order); s1=b''
    for q in keep:
        s=one if q in one.ch else c.sets[0]; o=0
        for h in s.ch:
            if h==q: break
            o+=clips.wide(h,s.comp)
        s1+=s.data[o:o+clips.wide(q,s.comp)]
    def counts(ch): t=[order(q)[0] for q in ch]; a=[sum(1 for v in t if v<i) for i in range(7)]; return a+[a[-1]]*3
    end=start+beats; head=old[:17]+struct.pack('<3f',start,end,beats/m.long)+old[29:46]; tail=b''
    for ch,n in ((live,N),(keep,1),([],N)): tail+=pu(len(ch))+b''.join(map(ps,ch))+b''.join(map(pu,counts(ch)))+pu(1)+pu(n)
    return head,c.trans,c.events if not c.ev else ps('')+ps('')+pu(0),tail+s0+s1,(start,end),min(low),np.median(low)
def finish(x,made,pack):
    """the set again: the new clips' ways into each other start and end where the new clips do, on the same beat"""
    span={n:v[4] for n,v in made.items()}; old={n:clips.read(b) for (c,n),b in zip(x.entries,x.bodies) if c=='CharClipSamples'}; bodies=[]
    for (c,n),b in zip(x.entries,x.bodies):
        if c=='CharClipSamples':
            q=old[n]; trans=made[n][1] if n in made else q.trans; t=pu(len(trans))
            for to,ways in trans:
                if n in made or to in made:
                    a0,a1=span.get(n,(q.start,q.end)); w=old[to]; b0,b1=span.get(to,(w.start,w.end)); into=b0+.1 if to in made else (ways[0][1] if ways else b0+.1); last=(a1-.4) if n in made else (ways[0][0] if ways else a1-.4); ways=[(into+math.floor(last-into),into)]
                t+=ps(to)+pu(len(ways))+b''.join(struct.pack('<2f',*w) for w in ways)
            if n in made: h,_,e,s=made[n][:4]; b=h+t+e+s
            else: a=b[:46]; r=milo.R(b,46); 
            if n not in made: tail=q.events+b[len(b)-len(rest(b)):]; b=a+t+tail
        elif c=='CharBone': b=placed(b,n)
        bodies.append(b)
    x.bodies=bodies; return milo.write(x)
def job(a):
    FALL.clear(); r=make(*a); return r,dict(FALL)
def rest(b): # from the sample sets' headers on
    r=milo.R(b,46)
    for _ in range(r.u32()): r.str(); r.take(8*r.u32())
    r.str(); r.str()
    for _ in range(r.u32()): r.f(); r.str()
    return b[r.o:]
def placed(b,n): return b
if __name__=='__main__':
    import multiprocessing; pool=multiprocessing.Pool(4)
    m=milo.parse(gh2.read('char/alterna1/og/gen/alterna1.milo_ps2',own=True)); B=midori.frame(m); O=T+'pack/characters/midori1/'; R=lambda k:milo.parse(gh2.read(f'char/alterna1/anims/gen/alterna1_{k}.milo_ps2',own=True))
    def still(x,n,bone): # where a hand is on the guitar, as a clip of the hands' has it
        c=clips.read(dict(zip([k for _,k in x.entries],x.bodies))[n]); l=np.r_[clips.turn(next(v for s in c.sets for v in [clips.value(s,bone+'.quat',0)] if v is not None)),[next(v for s in c.sets for v in [clips.value(s,bone+'.pos',0)] if v is not None)]]; return l
    fret,strum,main,ui=R('fret'),R('strum'),R('main'),R('ui')
    hands={'R':(B['bone_strum.mesh'][1],still(strum,'strum_open','bone_strum_hand')),'L':(B['bone_fret.mesh'][1],still(fret,'finger_open','bone_fret_hand'))}
    for x,which,name in ((main,MAIN,'moves'),(ui,{'ui_loop':' '.join(f'frontend+gh3_guit_midori_a_intro{i}' for i in(2,4,3))},'moves_menu')):
        body=dict(zip([n for _,n in x.entries],x.bodies)); names={n for c,n in x.entries if c=='CharBone'}; need={q.rsplit('.',1)[0]+'.trans' for q in POS+QUAT+ROTZ}; print(name,'not declared:',need-names,[n for n in names if 'facing' in n])
        got=pool.map(job,[(body[n],f,B,hands) for n,f in which.items()]); made=dict(zip(which,[g for g,_ in got])); [FALL.setdefault(k,[]).extend(v) for _,l in got for k,v in l.items()]
        if name=='moves': print('lowest toe',{n:(round(v[5],1),round(float(v[6]),1)) for n,v in made.items()}); print('arms short by',{s:(np.median(v).round(1),np.percentile(v,95).round(1)) for s,v in FALL.items()})
        b=finish(x,made,1); open(O+name+'.milo','wb').write(b); print(name,len(b)>>10,'KB')
    for n in ('fret','strum'): open(O+f'moves_{n}.milo','wb').write(gh2.read(f'char/alterna1/anims/gen/alterna1_{n}.milo_ps2',own=True))
