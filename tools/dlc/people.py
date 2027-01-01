"""One pack for each character there is more to wear for, whatever game it is from: people.py <folder> [character ...] writes <folder>/<character>.zip.
What neochar.py, gh3char.py and midori.py made is in DLC_WORK/pack_gh4, pack_gh3 and pack, under the names those gave; here an outfit
gets its own: <character>_<outfit>."""
import os,sys,re,json,struct,zipfile
sys.path[:0]=[os.path.dirname(os.path.abspath(__file__))+q for q in('/characters','')]
import milo,retarget,gh2
T=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'
FILES=('model.milo','menu.milo','highway.bmp',*(f'photo{i}.bmp' for i in range(4)))
# character: (name, whose outfits they are (none: a character of the pack's own), [(outfit, name, where it was made, what it was called there, whose moves)])
bh=lambda who,n,name,base:(f'bh{n}',name,'pack_gh4',f'gh4_{who}1',base)
WHO={
'axel':('Axel Steel','metal',[bh('axel2',2,'STUDS AND STRIPES','metal1'),bh('axel4',4,'BULLET BELT','metal1')]),
'casey':('Casey Lynch','rock',[('ghm','BATTERY ACID','pack_gh4','gh4_caseym1','rock1'),bh('casey4',4,'DENIM AND STUDS','rock1'),bh('casey5',5,'POP ART','rock1')]),
'clive':('Clive Winston','classic',[('wt','THE WORLD TOURIST','pack_gh4','gh4_clivewt1','classic'),('ghm','RIDE THE LIGHTNING','pack_gh4','gh4_clivem1','classic'),bh('clive1',1,'STRIPED BELLS','classic'),bh('clive3',3,'RED HAT','classic')]),
'eddie':('Eddie Knox','rockabill',[bh('eddie3',3,'ACE OF SPADES','rockabill1')]),
'izzy':('Izzy Sparks','glam',[bh('izzy2',2,'FUR COAT','glam1'),bh('izzy4',4,'HARLEQUIN','glam1')]),
'johnny':('Johnny Napalm','punk',[bh('johnny5',5,'ARMY SURPLUS','punk1')]),
'judy':('Judy Nails','alterna',[('gh3','TORN AND FRAYED','pack_gh3','gh3_judy1','alterna1'),bh('judybh',5,'CHECKERED PAST','alterna1')]),
'lars':('Lars Umlaut','deathmetal',[bh('lars1',1,'HORNS AND FUR','deathmetal1'),bh('lars2',2,'STITCHED HIDE','deathmetal1')]),
'midori':('Midori','',[('gh3a',"SCHOOL'S OUT",'pack','testpack_midori1',None),('gh3b','BIG IN JAPAN','pack','testpack_midori2',None),
  bh('midoribh',1,'STRAWBERRY LIME','alterna1'),bh('midoripet',3,"TEACHER'S PET",'alterna1'),bh('midoricap',4,'CHERRY BOMB','alterna1')]),
'pandora':('Pandora','goth',[bh('pandora2',2,'RED RIDING','goth1'),bh('pandora3',3,'COFFIN CUTIE','goth1'),bh('pandora4',4,'CYBER GOTH','goth1')]),
'xavier':('Xavier Stone','funk1',[('gh3','PURPLE DAZE','pack_gh3','gh3_xavier1','funk1')]),
}
def renamed(b,a,z):
    """a .milo put together anew under another name: its blocks tell their sizes"""
    d=milo.parse(b); assert d.name==a,(d.name,a); d.name=z; d.root=called(d.root,a,z); d.bodies=[called(q,a,z) for q in d.bodies]; o=milo.write(d)
    k=milo.parse(o); assert k.name==z and k.entries==d.entries and [bytes(q) for q in k.bodies]==[bytes(q) for q in d.bodies]; return o
def called(b,a,z):
    """bytes with its own name changed wherever it stands: alone, or in the path of its moves; each string has its length before it"""
    a,z=a.encode(),z.encode(); out=[]; o=0; pre=b'../../anims/'
    for m in re.finditer(re.escape(a),b):
        i=m.start()-(len(pre) if b[m.start()-len(pre):m.start()]==pre else 0); n,=struct.unpack_from('<I',b,i-4); s=b[i:i+n]
        assert s==a or s in [pre+a+b'_'+k+b'.milo' for k in(b'main',b'ui',b'fret',b'strum')],(s[:80],i)
        t=s.replace(a,z); out+=[b[o:i-4],struct.pack('<I',len(t)),t]; o=i+n
    return b''.join(out)+b[o:]
def packed(who,out):
    name,of,L=WHO[who]; F={}; people={}
    for oid,title,src,was,base in L:
        at=f'{T}{src}/characters/{was.split("_",1)[1]}/'; to=f'characters/{oid}/'
        for n in sorted(os.listdir(at)):
            if n.endswith(('.txt','.png')) or n=='portrait.bmp' and base: continue
            b=open(at+n,'rb').read(); F[to+n]=renamed(b,was,f'{who}_{oid}') if n in('model.milo','menu.milo') else b
        for f,end in(('model',''),('menu','_ui')) if base else(): # nothing may hang from the name of the one it was made from: it would not be drawn
            old=milo.parse(gh2.read(f'char/{base}/og/gen/{base}{end}.milo_ps2',own=True)).name; d=milo.parse(F[to+f+'.milo'])
            for k in('main','fret','strum') if f=='model' else('ui',): # its moves are asked for under its own name, and GH2 has them to fit
                m=f'../../anims/{who}_{oid}_{k}.milo'.encode(); assert any(m in bytes(b) for b in[d.root,*d.bodies]),(who,oid,f,'does not ask for its own',k); assert gh2.read(f'char/{base}/anims/gen/{base}_{k}.milo_ps2',own=True),(base,k)
            for q in{old,base}: assert not any(struct.pack('<I',len(q))+q.encode() in bytes(b) for b in[d.root,*d.bodies]),(who,oid,f,'still hangs from',q)
        if base: retarget.body(F[to+'model.milo']) # by the game's own code: its moves can be fitted to this one
        assert all(to+n in F for n in(FILES if base else FILES[:2])),(oid,sorted(F)); people.setdefault(base,[]).append(dict(id=oid,name=title,files=to[:-1]))
    C=[]
    for base,o in people.items():
        if not base: C.append(dict(id='midori',name=name,show_as='character',description='Straight from Tokyo, louder than she looks.',moves='own',donor='alterna1',portrait='characters/gh3a/portrait.bmp',outfits=o)); of='midori_midori'
        else: C.append(dict(id=f'more',name=name,show_as='outfit',outfit_of=of,base_character=base,outfits=o))
    for c in C: assert c.get('portrait') is None or c['portrait'] in F,(who,'has no',c['portrait']) # the game leaves the whole pack out otherwise
    j=dict(format=1,id=who,name=name,version='1.0',songs=[],guitars=[],characters=C); p=f'{out}/{who}.zip'
    with zipfile.ZipFile(p,'w',zipfile.ZIP_STORED) as z:
        z.writestr('pack.json',json.dumps(j,indent=2)+'\n')
        for n,b in F.items(): z.writestr(n,b)
    print(p,os.path.getsize(p)>>10,'KB',[o[0] for o in L])
if __name__=='__main__':
    os.makedirs(sys.argv[1],exist_ok=True)
    for w in sys.argv[2:] or WHO: packed(w,sys.argv[1])
