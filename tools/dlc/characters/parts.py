"""Takes the pieces a character is made of off the user's own Rock Band 2 disc -> DLC_WORK/rb2/parts"""
import os,re
from who import *
import rb2
v,s,t=rb2.table(); n=0
for e in t:
    if re.search(look.PARTS,e[0]):
        p=WORK+'rb2/parts/'+e[0]; os.makedirs(os.path.dirname(p),exist_ok=True); open(p,'wb').write(rb2.read(e,s)); n+=1
print(n,'pieces')
