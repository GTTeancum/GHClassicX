"""Guitar Hero 3's PS2 skins, pictures and skeletons, read."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import struct,zlib,itertools,numpy as np
def key(s): return zlib.crc32(s.lower().encode())^0xffffffff
def names():
    b=['Bone_Control_Root','Bone_Root','Control_Root','Bone_Pelvis','Bone_Stomach_Lower','Bone_Stomach_Upper','Bone_Chest','Bone_Neck','Bone_Head','Bone_Head_Top_Scale','Bone_Jaw','Bone_Chin','Bone_Tongue','Bone_Guitar_Body','Bone_Guitar_Neck','Bone_Guitar_Strum_Pos','Bone_Guitar_Fret_Pos','Bone_Guitar_String_1','Bone_Mic_Stand','Bone_Mic_Microphone','Bone_Mic_Adjust_Height','Bone_Mic_Adjust_Angle','Bone_Split_Skirt','Bone_Nose','Bone_Camera','Bone_Trajectory','Bone_Forehead','Bone_Skirt','Bone_Hair','Bone_IK_Hand_Strum','Bone_IK_Hand_Slave_R','Bone_IK_Hand_Slave_L','Bone_IK_Hand_Guitar_L','Bone_IK_Hand_Guitar_R','Bone_IK_Foot_Slave_L','Bone_IK_Foot_Slave_R','Bone_Lip_Lower_Mid','Bone_Lip_Upper_Mid','Bone_Brow_Mid','Bone_Lips_Lower_Guide','Bone_Lips_Upper_Guide','Bone_Lip_Lower_Center','Bone_Lip_Upper_Center','Bone_Lip_Upper','Bone_Lip_Lower','Bone_Tongue_Mid']
    parts='Collar Shoulder Bicep Forearm Palm Hand Wrist Twist_Forearm Twist_Bicep Bicep_Twist Bicep_Twist_Top Bicep_Twist_Mid Forearm_Twist Twist_Wrist Twist_Thigh Thigh Thigh_Twist Twist_Bicep_Top Twist_Bicep_Mid Knee Ankle Toe Foot Split_Skirt Skirt Eye Eyelid Eyelid_Upper Eyelid_Lower Brow Brow_Inner Brow_Outer Brow_Middle Brow_Mid Eyebrow_Inner Eyebrow_Outer Cheek Lip Lip_Corner Lip_Upper Lip_Lower Lip_Upper_Corner Lip_Lower_Corner Lip_Mid Mouth Mouth_Corner Bosom Breast Elbow Lid Lid_Upper Lid_Lower Nostril Jaw Pinky Pinkie Hand_Pinkey Hand_Strum IK_Hand IK_Foot IK_Hand_Guitar IK_Hand_Slave IK_Foot_Slave Eye_Lid_Upper Eye_Lid_Lower Nose Temple'.split()
    for f in ['Thumb','Index','Middle','Ring','Pinkey','Pinky','Pinkie']:
        for q in ['Base','Mid','Tip','Top']: parts.append(f'Hand_{f}_{q}')
    for p in parts:
        for s in 'LR': b+=[f'Bone_{p}_{s}',f'Bone_{s}_{p}']
    for i in range(1,31): b+=[f'Bone_ACC_{i:02}',f'Bone_Acc_{i}',f'Bone_Accessory_{i:02}',f'Cloth_{i:02}',f'Cloth_{i}',f'Bone_Cloth_{i}']
    return {key(n):n for n in b}
def skeleton(d):
    _,n,_,_,nm,par,_,_,_,inv,pos,rot=struct.unpack_from('<12I',d,0); N=names()
    keys=struct.unpack_from(f'<{n}I',d,nm); up=struct.unpack_from(f'<{n}I',d,par)
    k={q:i for i,q in enumerate(keys)}
    return [N.get(q,f'{q:08x}') for q in keys],[k.get(q,-1) for q in up],np.frombuffer(d,'<f4',4*n,pos).reshape(n,4)[:,:3],np.frombuffer(d,'<f4',4*n,rot).reshape(n,4),np.frombuffer(d,'<f4',16*n,inv).reshape(n,4,4)
def skin(d):
    """its meshes, one after another, each behind a tag saying how long it is"""
    out=[]; o=0x30+0x90*struct.unpack_from("<I",d,4)[0] # behind what it says of each
    while o+16<=len(d):
        t,=struct.unpack_from('<I',d,o); n=(t&0xffff)*16
        if t>>28&7!=6 or not n: break
        out+=part(d[o:o+16+n]); o+=16+n
    return out
def part(d):
    """[(positions, normals, uvs, bones n x 3, weights n x 3, triangles)] for each of its meshes"""
    out=[]; o=8; slots={}; cur=None; st=None
    def batch(b):
        P,N,U=b['p'],b['n'],b['u']; n=len(P); runs=[];total=0;it=iter(b['c'])
        for e in it:
            c=e[0]//3; runs.append((c,[a for a in e[1:] if a or False])); total+=c
            if total>=n: break
        assert total==n,(total,n,b['c'])
        rest=list(it)[1:-1]
        for a,bone,*_ in rest: slots[a]=(bone-1)//3
        runs=runs[::-1] # the points of the last of them come first
        base=len(cur['p']); out_={}; at=b['out']+1; i=0
        for c,addrs in runs:
            for _ in range(c):
                u,v,x,y=U[i]; w1,w2=(x>>10&31)/32,(y>>10&31)/32
                k=len(addrs); w=[1,0,0] if k==1 else [w1,1-w1,0] if k==2 else [w1,w2,max(0,1-w1-w2)]
                cur['two'].append((k,w1,w2))
                cur['p'].append(np.array(P[i])/4096); cur['n'].append(np.array(N[i][:3])/127); cur['uv'].append((u/4096,v/4096))
                cur['b'].append([slots[a] for a in addrs]+[0]*(3-k)); cur['w'].append(w)
                for z in (y,x): 
                    a=(z&0x3ff)-at; assert a%3==0; out_[a//3]=(base+i,z>>15)
                i+=1
        for s,t in b['copy']:
            q=(t&0x3ff)-at; assert q%3==0; s&=0x3ff; a=s-at # one of its own, or of the batch before, still in the other half of memory
            out_[q//3]=((out_[a//3] if a>=0 and a//3 in out_ and (s<0x2b0)==(at<0x2b0) else before[s])[0],t>>15)
        before.clear(); before.update({at+3*q:v for q,v in out_.items()})
        assert sorted(out_)==list(range(b['loop'])),(len(out_),b['loop'])
        for j in range(b['loop']):
            if j>=2 and not out_[j][1]:
                t=[out_[j-2][0],out_[j-1][0],out_[j][0]]
                if len(set(t))==3: cur['t'].append(t)
    b=None; before={}
    while o+4<=len(d):
        w,=struct.unpack_from('<I',d,o); im=w&0xffff; num=w>>16&255; c=w>>24&0x7f; o+=4
        if c&0x60==0x60:
            vn=(c>>2&3)+1; vl=c&3; wide=(4,2,1)[vl]; size=((num or 256)*vn*wide+3)&~3; un=im>>14&1
            a=np.frombuffer(d,{1:'u1' if un else 'i1',2:'<u2' if un or vn==4 else '<i2',4:'<f4'}[wide],num*vn,o).reshape(num,vn); o+=size
            if b is None: b={'c':[],'copy':[]}
            if vn==3 and wide==2: b['p']=a
            elif vn==4 and wide==2:
                if 'u' not in b: b['u']=a.astype(int)
                else:
                    e=a.astype(int).reshape(-1,2).tolist(); tag=next(q for q in e if q[0]>>15 and q[1] in(0x160,0x2b0))
                    b['loop'],b['out']=tag[0]&0x7fff,tag[1]; b['copy']=[q for q in e if q is not tag and q[0]]
            elif un: b['c']+=[tuple(int(q) for q in r) for r in a]
            else: b['n']=a
        elif c in(0x50,0x51): o+=im*16
        elif c in(0x30,0x31): o+=16
        elif c==0x20: o+=4
        elif c in(0x14,0x17):
            if b and 'p' in b: batch(b)
            b=None
        elif c in(0,1,2,5,6,7,0x10,0x11,0x13,4,3):
            if c==3:
                cur={'p':[],'n':[],'uv':[],'b':[],'w':[],'t':[],'two':[]}; out.append(cur); slots.clear()
        else: break
    return out
KEEP=WORK+'gh3keep/'
class Move:
    """A .ska: each bone's turns and places by time (sixtieths)"""
    TQ=TT=None
    def __init__(m,d,rest):
        if Move.TQ is None: Move.TQ,Move.TT=(np.frombuffer(open(KEEP+f'anims+standardkey{c}.bin','rb').read(),'<i2').reshape(256,4) for c in 'qt')
        m.long,=struct.unpack_from('<f',d,8); nb=d[13]; qs,ts=struct.unpack_from('<2I',d,0x28); Q=struct.unpack_from(f'<{nb}H',d,0x30); T=struct.unpack_from(f'<{nb}H',d,0x30+2*nb)
        o=0x30+4*nb+16; assert 0<=len(d)-(o+qs+ts)<4; m.q=[];m.t=[]; m.rest=rest
        for n in Q:
            e=o+n; k=[]
            while o<e:
                h,=struct.unpack_from('<H',d,o); o+=2; v=[0,0,0]
                if h&0x7800==0x4000: v=[int(q) for q in Move.TQ[d[o]][:3]]; o+=1
                else:
                    for i in range(3):
                        if h&0x4000 and h&(0x2000>>i): v[i]=int(Move.TQ[d[o]][3]); o+=1
                        else: v[i],=struct.unpack_from('<h',d,o); o+=2
                x=np.array(v)/32768; w=max(0,1-x@x)**.5; k.append((h&0x7ff,np.array([*x,-w if h>>15 else w])))
            assert o==e; m.q.append(k)
        for n in T:
            e=o+n; k=[]
            while o<e:
                h=d[o]; o+=1
                if h&0x40: t=h&0x3f
                else: t,=struct.unpack_from('<H',d,o); o+=2
                if h&0x80: v=[int(q) for q in Move.TT[d[o]][:3]]; o+=1
                else: v=struct.unpack_from('<3h',d,o); o+=6
                k.append((t,np.array(v)/256))
            assert o==e,(o,e); m.t.append(k)
    @staticmethod
    def at(k,t,quat):
        if t<=k[0][0] or len(k)==1: return k[0][1]
        for (a,x),(b,y) in zip(k,k[1:]):
            if t<=b:
                f=(t-a)/(b-a) if b>a else 1
                if quat and x@y<0: y=-y
                v=x+(y-x)*f; return v/np.linalg.norm(v) if quat else v
        return k[-1][1]
    def pose(m,t):
        """every bone's world, 4 x 3"""
        n,p,pos,rot,_=m.rest; W=[]
        for i in range(len(n)):
            q=m.at(m.q[i],t,1) if m.q[i] else rot[i]; v=pos[i]+(m.at(m.t[i],t,0) if m.t[i] else 0)
            l=np.r_[turn(q),v[None]]; w=W[p[i]] if p[i]>=0 else None
            W.append(l if w is None else np.r_[l[:3]@w[:3],l[3:]@w[:3]+w[3:]])
        return W
def turn(q):
    x,y,z,w=q; return np.array([[1-2*(y*y+z*z),2*(x*y-z*w),2*(x*z+y*w)],[2*(x*y+z*w),1-2*(x*x+z*z),2*(y*z-x*w)],[2*(x*z-y*w),2*(y*z+x*w),1-2*(x*x+y*y)]])
