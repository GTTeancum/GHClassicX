"""A photo of Backyard Bash for the menus, drawn on this PC: gh3photo.py <folder of the yard's own files> <out.png>"""
import os,sys,ctypes,subprocess,numpy as np
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; sys.path.insert(0,HERE)
import gh3venue
from PIL import Image
SRC,LIB=HERE+'gh3photo.c',WORK+'gh3photo.dll'
def drawer():
    if not os.path.exists(LIB) or os.path.getmtime(LIB)<os.path.getmtime(SRC):
        subprocess.run(['C:/msys64/clang64/bin/clang.exe','-O2','-shared','-static','-o',LIB,SRC],check=True,env={**os.environ,'PATH':'C:/msys64/clang64/bin;'+os.environ['PATH']})
    return ctypes.CDLL(LIB)
def shot(S,eye,at,fov,W,H,bg=(.05,.06,.12)):
    R=drawer(); eye,at=np.array(eye,float),np.array(at,float); f=at-eye; f/=np.linalg.norm(f); r=np.cross([0,1,0],f); r/=np.linalg.norm(r); u=np.cross(f,r); im=np.zeros((H,W,3),'f4'); im[:]=bg; zb=np.zeros((H,W),'f4'); F=W/2/np.tan(np.radians(fov/2)); fp=lambda a,t:a.ctypes.data_as(ctypes.POINTER(t))
    for m in sorted(S,key=lambda m:m['alpha']!=10): # what is solid first
        q=m['p']-eye; v=np.ascontiguousarray(np.c_[q@r,q@u,q@f,m['uv'],m['c']].astype('f4')); t=np.ascontiguousarray(m['t'].astype('i4')); mode={0x48:2,0x42:3,0x44:1}.get(m['alpha']&255,0)
        x=(m['im'] if m['im'] is not None else np.full((4,4,4),128,'u1')).copy(); x[...,3]=(x[...,3].astype(int)*2).clip(0,255); x=np.ascontiguousarray(x); h,w=x.shape[:2]
        R.mesh(fp(im,ctypes.c_float),fp(zb,ctypes.c_float),W,H,ctypes.c_float(F),fp(v,ctypes.c_float),fp(t,ctypes.c_int),len(t),fp(x,ctypes.c_ubyte),w,h,mode,ctypes.c_float(.02 if mode else .4))
    return Image.fromarray((im.clip(0,1)*255).astype('u1'))
if __name__=='__main__': shot(gh3venue.scene(sys.argv[1]),(1.5,1.2,19),(0,.9,0),52,960,480).transpose(Image.FLIP_LEFT_RIGHT).save(sys.argv[2])
