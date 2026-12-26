"""Which character is being made, and where his files are: DLC_CHARACTER names his folder here, DLC_WORK the folder with what came off the discs"""
import os,sys
sys.dont_write_bytecode=True; HERE=os.path.dirname(os.path.abspath(__file__)).replace('\\','/')+'/'
WORK=os.environ['DLC_WORK'].replace('\\','/').rstrip('/')+'/'; WHO=os.environ['DLC_CHARACTER']; OWN=HERE+WHO+'/'
OUT=WORK+'characters/'+WHO+'/'; os.makedirs(OUT,exist_ok=True)
for d in(HERE+'../',HERE,OWN):
    if d not in sys.path: sys.path.insert(0,d)
import look; PACK=WORK+'pack/characters/'+look.OUTFIT+'/'
