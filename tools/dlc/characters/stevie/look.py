"""What is Stevie's own in the steps the characters share"""
import numpy as np
OUTFIT='stevie1'; PREFIX='srv'; RIG='srv'
PARTS=r"^char/male/(gen/|outfits/gen/|outfits/heads/|outfits/hair/|outfits/facehair/|outfits/eyes/|outfits/hands/|outfits/torso/(gen/)?(openshirthippy|openshirt|malerockjacket|tanktopscarf|drugrug|fringeshirt|frillyshirt|buttonedshirt|scarfandnecklaces|malediscoshirt|customleatherjacket|malegothblouse|loosedapperjacket|naked)|outfits/legs/(gen/)?(malerockpants|bootcut|jeansstudded|jeansbelt|sashandpants|malebellbottoms|leatherpants|jeansbleached)|outfits/feet/(gen/)?(cowboyboots|fringeboots|studdedcowboyboots|westernslipons|malerockboots)|outfits/wrist/|outfits/rings/|outfits/earrings/)|^char/gen/"
HEAD=1.12; NECK=1.22; DOWN=np.array([0,-1.0,-1.75]) # the neck of Rock Band's body is short and broad: the head comes down to it
MUSCLE=1.5
SIZE=dict(head_skin=(256,256),hair=(256,256),torso=(256,256),legs=(256,256),body_skin=(256,256),feet=(128,128),patch=(32,32),hat=(256,128),mouth=(64,64),eyes=(64,64),eyebrows=(64,64))
OPEN=('hair','patch','torso','legs','eyebrows') # seen from behind too
bang=lambda k:k[5] in'LR' and k[-1] in'23'; BANG='hair-%s-02'; BACK='hair-back-01'
PHOTOS=((25,69,20),(0,69,20),(-35,69,20),(15,69,20)) # the portraits: turn, middle and height of each
