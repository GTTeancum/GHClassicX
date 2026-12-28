"""opens a model whose bytes hold the end mark by chance: the split that puts every object's own first word where it belongs"""
import milo,struct
FIRST={'Mesh':28,'Trans':9,'Mat':27,'Group':12}
def opened(b):
    x=milo.parse(b)
    if hasattr(x,'bodies'): return x
    extra=len(x.segs)-x.want; assert extra==1,(len(x.segs),x.want)
    def score(i):
        s=x.segs[:i]+[x.segs[i]+milo.MARK+x.segs[i+1]]+x.segs[i+2:]; return sum(len(q)>=4 and struct.unpack_from('<I',q)[0]==FIRST[c] for (c,_),q in zip(x.entries,s[1:]) if c in FIRST),i,s
    best=max((score(i) for i in range(len(x.segs)-1)),key=lambda t:t[0]); want=sum(c in FIRST for c,_ in x.entries); assert best[0]==want,(best[:2],want)
    n=x.entries[best[1]-1] if best[1] else 'root'; print('  a mark inside',n); x.root,x.bodies=best[2][0],best[2][1:]; return x
