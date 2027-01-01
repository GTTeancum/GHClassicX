"""The game's own retargeting (port/moves.c), run on this PC: moves(base, model.milo) -> the base character's four files of moves, fitted to that body"""
import ctypes,os,subprocess,struct,sys
HERE=os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0,HERE+'/..'); import gh2
SRC=HERE+'/../../../port/moves.c'; LIB=os.environ['DLC_WORK']+'/moves.dll'; BONES=56
if not os.path.exists(LIB) or os.path.getmtime(LIB)<max(os.path.getmtime(SRC),os.path.getmtime(SRC[:-1]+'h')):
    subprocess.run(['C:/msys64/clang64/bin/clang.exe','-O2','-Wall','-Wextra','-Werror','-DMOVES_ALONE','-shared','-static','-o',LIB,SRC,'-Wl,--export-all-symbols'],check=True,env={**os.environ,'PATH':'C:/msys64/clang64/bin;'+os.environ['PATH']})
L=ctypes.CDLL(LIB)
class Body(ctypes.Structure): _fields_=[('local',ctypes.c_float*(BONES*12)),('has',ctypes.c_uint8*BONES),('chest',ctypes.c_uint8)]
class Things(ctypes.Structure): _fields_=[('a',ctypes.c_uint32*4),('list',ctypes.c_uint8*(24<<10))]
def blocks(b):
    m,first,n,big=struct.unpack_from('<4I',b); o=first
    for i in range(n):
        s,=struct.unpack_from('<I',b,16+4*i); q=b[o:o+s]; o+=s
        if m==0xCBBEDEAF: k=L.unpacked(q,s,None,0); assert k>0; r=ctypes.create_string_buffer(k); assert L.unpacked(q,s,r,k)==k; yield r
        else: assert m==0xCABEDEAF; r=ctypes.create_string_buffer(s); ctypes.memmove(r,q,s); yield r
def body(b):
    B=Body(); t=Things()
    for i,r in enumerate(blocks(b)): assert L.block_done(ctypes.byref(t),r,len(r),i==0,ctypes.byref(B),None,None),'a block is not understood'
    assert L.body_ready(ctypes.byref(B)),'bones are missing: '+str([i for i in range(BONES) if not B.has[i]]); return B
def fitted(b,base,own):
    t=Things(); out=[]
    for i,r in enumerate(blocks(b)): assert L.block_done(ctypes.byref(t),r,len(r),i==0,None,ctypes.byref(base),ctypes.byref(own)),'a block is not understood'; out.append(r.raw)
    first=max(0x210,16+4*len(out)); return (struct.pack('<4I',0xCABEDEAF,first,len(out),max(map(len,out)))+b''.join(struct.pack('<I',len(q)) for q in out)).ljust(first,b'\0')+b''.join(out)
def moves(base,model):
    a=body(gh2.read(f'char/{base}/og/gen/{base}.milo_ps2',own=True)); b=body(model); return {k:fitted(gh2.read(f'char/{base}/anims/gen/{base}_{k}.milo_ps2',own=True),a,b) for k in('main','ui','fret','strum')}
