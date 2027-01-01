"""gh3venue.py's yard as a pack: gh3venuepack.py <folder with venues/backyard> <where to>"""
import os,sys,json,zipfile
src,out=sys.argv[1:]; os.makedirs(os.path.dirname(out),exist_ok=True)
j=dict(format=1,id='gh3v',name='Guitar Hero III Venues',version='1.0',songs=[],guitars=[],characters=[],venues=[dict(id='backyard',name='Backyard Bash',game='Guitar Hero III',like='small1',files='venues/backyard')])
with zipfile.ZipFile(out,'w',zipfile.ZIP_STORED) as z:
    z.writestr('pack.json',json.dumps(j,indent=2)+'\n')
    for n in('venue.dtb','shots.milo','shots_versus.milo','shots_coop.milo','people.milo','room.milo','lights.milo','photo.bmp','photo_small.bmp'): z.write(f'{src}/venues/backyard/{n}',f'venues/backyard/{n}')
print(out,os.path.getsize(out)>>10,'KB')
