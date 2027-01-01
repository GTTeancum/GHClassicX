"""Takes what the packs need off Guitar Hero III's PS2 disc: gh3take.py
The disc's image is the .iso in DLC_DISCS/d_gh3. To DLC_WORK go Midori with her moves (gh3keep), Judy and Xavier (gh3new) and
Backyard Bash (party), each file by its name on the disc with + for a slash."""
import os,sys,re,struct,zlib
HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'; WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; sys.path.insert(0,HERE)
import neo
WANT={'gh3keep':r'^(anims/band/guitarist/midori/.*|anims/standardkey[qt]\.bin.*|anims/rig/defaults/gh3_guitarist_midori_default\.ska.*|models/guitarists/midori_[12](_color\d)?\.(skin|tex)\.ps2|images/highway/highway_midori_fm_01.*|images/magphotos/photo_midori_[12](_color\d)?\.img.*|images/menuscreens/characterselect/character_mug_midori_[ab]\.img.*|skeletons/gh3_guitarist_midori\.ske.*)$',
 'gh3new':r'^(models/guitarists/(judy|xavier)_1\.(skin|tex).*|images/highway/highway_(judy|xavier)_fm_01.*|images/magphotos/photo_(judy|xavier)_1\.img.*|images/menuscreens/characterselect/character_mug_(judy|xavier)_a.*|.*gh3_guitarist_(judy|xavier)\.ske.*)$',
 'party':r'^zones/z_party/z_party\.pak\.ps2$'}
crc=lambda s:zlib.crc32(s.encode())^0xffffffff
YARD={'geom.bin':(crc('.geom'),0xdab62b4d),'tex.bin':(crc('.tex'),0x4b2005e8),'zone.qb':(crc('.nqb'),0xc7c2cebb),'gfx.qb':(crc('.nqb'),0xce5ea78d)} # kind and name in the yard's package
def parts(d):
    """(kind, name): what is in a package"""
    o=0; r={}
    while o+32<=len(d):
        ty,at,z,n,_,_,_,fl=struct.unpack_from('<8I',d,o)
        if ty in(crc('.last'),crc('last')): break
        r[ty,n]=d[o+at:o+at+z]; o+=32+(160 if fl&32 else 0)
    return r
if __name__=='__main__':
    disc=neo.Disc('d_gh3')
    for to,want in WANT.items():
        os.makedirs(WORK+to,exist_ok=True); L=[n for n in disc.at if re.match(want,n)]; assert L,(to,'nothing of it is on this disc')
        for n in L: open(WORK+to+'/'+n.replace('/','+').replace(':','_'),'wb').write(disc.get(n))
        print(to,len(L),'files')
    open(WORK+'mid_gh3_guitarist_midori.ske.ps2','wb').write(disc.get('skeletons/gh3_guitarist_midori.ske.ps2'))
    p=parts(open(WORK+'party/zones+z_party+z_party.pak.ps2','rb').read())
    for n,k in YARD.items(): open(WORK+'party/'+n,'wb').write(p[k])
