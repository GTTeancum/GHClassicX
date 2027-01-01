"""Takes the guitars and basses off Rock Band 2's Wii disc: rb2take.py
DLC_RB2 (or DLC_WORK/rb2/x/files) is the disc's files, with gen/main_wii.hdr; what is taken goes to DLC_WORK/rb2/f."""
import os,sys,re
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); import rb2
if __name__=='__main__':
    _,sizes,t=rb2.table(); n=0
    for e in t:
        if not re.match(r'char/instruments/(guitar|bass)/',e[0]) or '..' in e[0]: continue
        p=rb2.WORK+'rb2/f/'+e[0]; os.makedirs(os.path.dirname(p),exist_ok=True); d=rb2.read(e,sizes)
        if not os.path.exists(p) or open(p,'rb').read()!=d: open(p,'wb').write(d)
        n+=1
    assert n,'no guitars on this disc'; print('rb2/f',n,'files')
