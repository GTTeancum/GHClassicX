"""Makes the pack: pack.json and its files, stored as they are, into one zip."""
import os,sys;HERE=os.path.dirname(os.path.abspath(__file__)).replace("\\","/")+"/";WORK=os.environ["DLC_WORK"].replace("\\","/").rstrip("/")+"/" # the folder with what was taken off the discs, and where what is made goes
import json,os,sys,zipfile
S=WORK
sys.path.insert(0,HERE)
from guitars import listed,of_gh2
P=S+'pack/'; ID='testpack'
def finishes(fs): return [{'id':k,'name':n,'description':n+' finish.','model':f'guitars/{k}.milo','material':f'{ID}_{k}.mat'} for k,n,_ in fs]
j={'format':1,'id':ID,'name':'DLC Test Pack','version':'1.0',
 'guitars':of_gh2([{'id':k,'type':t,'name':n,'description':d,'finishes':finishes(fs)} for k,t,n,d,fs in listed()])}
if os.path.isdir(P+'characters/midori1'):
    j['characters']=[{'id':'midori','name':'Midori','show_as':'character','description':'Straight from Tokyo, louder than she looks.','moves':'own','donor':'alterna1','portrait':'characters/midori1/portrait.bmp',
      'outfits':[{'id':k,'name':n,'files':'characters/'+k} for k,n in (('midori1','SCHOOL\'S OUT'),('midori2','BIG IN JAPAN')) if os.path.isdir(P+'characters/'+k)]}]
text=json.dumps(j,indent=2)
os.makedirs(S+'disc/DLC',exist_ok=True); out=S+'disc/DLC/testpack.zip'
with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
    z.writestr('pack.json',text)
    for d,_,fs in os.walk(P):
        for f in sorted(fs):
            n=os.path.relpath(os.path.join(d,f),P).replace('\\','/')
            if not n.endswith(('.txt','.png')): z.write(os.path.join(d,f),n)
print(out,os.path.getsize(out)>>20,'MB',len(text)); open(S+'pack.json','w').write(text)
