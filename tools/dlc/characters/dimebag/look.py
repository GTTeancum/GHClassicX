"""What is Dimebag's own in the steps the characters share"""
import numpy as np
OUTFIT='dimebag1'; PREFIX='dime'; RIG='dimebag'
PARTS=r'^char/male/(gen/|outfits/gen/|outfits/heads/|outfits/hair/|outfits/facehair/(gen/head_\d+_(longgoatee|chingoatee|goatee)|(longgoatee|chingoatee|goatee)/)|outfits/eyes/|outfits/hands/|outfits/torso/(gen/)?(naked|deepcutsleeves|sleevelesstee|buttonedshirtchestpockets|cutoffjeanjacket|camotanktop)|outfits/legs/(gen/)?(cutoffs|cutoffshorts|cutoffsflannel|skullbaggyshorts|camopants|bulkycamopants|harajukucutoffs)|outfits/feet/(gen/)?(combatboots|bootswithlaces|eightholedocs)|outfits/wrist/)|^char/gen/'
HEAD=1.06; NECK=1.0; DOWN=np.zeros(3)
MUSCLE=1.2
SIZE=dict(head_skin=(256,256),hair=(256,256),torso=(256,256),legs=(256,256),body_skin=(256,256),feet=(128,128),goatee=(128,64),mouth=(64,64),eyes=(64,64),eyebrows=(64,64))
OPEN=('hair','goatee','torso','legs','eyebrows') # seen from behind too
bang=lambda k:'front' in k and k[-1] in'23'; BANG='hair-%s-front02'; BACK='hair-M-back01'
PHOTOS=((25,66,20),(0,58,40),(-35,67,17),(15,60,34)) # the portraits: turn, middle and height of each
