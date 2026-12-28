"""Stevie's card for the menus' column of portraits: inked by hand over his own model, on the paper of GH2's "not yet" card. 64 by 128, 16 inks"""
import os,sys,math,struct,numpy as np
sys.path.insert(0,os.path.dirname(os.path.dirname(os.path.abspath(__file__)))); from who import *
import gh2,milo; from PIL import Image,ImageDraw,ImageFilter
TO=PACK+'portrait.bmp'
X0,Y0,WD,HT=226,36,424,927; K=3; im=Image.new('L',(WD*K,HT*K),0); d=ImageDraw.Draw(im); M=lambda q:[((x-X0)*K,(y-Y0)*K) for x,y in q]
def curve(q,n=16):
    q=np.array(q,float); p=np.vstack([2*q[0]-q[1],q,2*q[-1]-q[-2]]); o=[]
    for i in range(1,len(p)-2):
        for t in np.linspace(0,1,n,endpoint=False): o.append(.5*(2*p[i]+(p[i+1]-p[i-1])*t+(2*p[i-1]-5*p[i]+4*p[i+1]-p[i+2])*t*t+(3*p[i]-p[i-1]-3*p[i+1]+p[i+2])*t**3))
    return np.array(o+[q[-1]])
def fill(q,c=255): d.polygon(M(curve(q+[q[0]])),fill=c)
def flat(q,c=255): d.polygon(M(q),fill=c)
def line(q,mid,c=255,a=1,b=1): # a brush: thin at its ends
    k=curve(q); n=len(k)
    for i,(x,y) in enumerate(k):
        t=i/(n-1); w=(a*(1-t)+b*t)*(1-4*t*(1-t))+mid*4*t*(1-t); d.ellipse([(x-X0-w/2)*K,(y-Y0-w/2)*K,(x-X0+w/2)*K,(y-Y0+w/2)*K],fill=c)
dot=lambda x,y,w,h,c=255: d.ellipse([(x-w-X0)*K,(y-h-Y0)*K,(x+w-X0)*K,(y+h-Y0)*K],fill=c)
# hat: a flat crown clear of the frame, silver discs round it, and the wide brim curling up at both sides
fill([(300,236),(298,170),(306,104),(326,74),(380,62),(460,58),(540,60),(594,72),(614,104),(622,170),(622,236)])
fill([(214,176),(232,206),(272,226),(330,236),(460,240),(590,234),(640,220),(690,186),(700,206),(668,262),(610,288),(540,298),(440,300),(340,296),(270,272),(226,232)])
line([(296,158),(380,166),(460,168),(540,166),(624,156)],8,0,6,6); line([(284,240),(360,252),(460,256),(560,252),(640,234)],9,0,5,5)
for x,y,w in((322,199,17),(378,205,27),(452,207,32),(528,205,28),(588,198,19)): dot(x,y,w,27); dot(x,y,w*.55,14,0); dot(x,y,w*.24,6)
line([(326,96),(316,120),(314,146)],11,0); line([(352,86),(346,106)],8,0)
# his outline on the far side, and hair behind it
line([(306,276),(302,340),(290,400),(288,456),(306,506),(326,556),(338,610),(362,656),(392,690)],9,255,6,6)
flat([(292,476),(306,520),(330,580),(344,640),(376,690),(350,760),(300,850),(262,880),(268,820),(236,838),(258,760),(228,770),(256,690),(238,668),(266,610),(256,560),(282,540)])
# sideburn and the hair round to the back
flat([(628,276),(636,320),(654,350),(662,400),(680,470),(700,480),(720,470),(720,276)]); flat([(720,480),(696,520),(672,580),(664,660),(676,760),(660,850),(640,940),(720,940)])
# brim's shadow, ragged
flat([(306,274),(640,274),(640,316),(612,292),(570,300),(540,288),(480,298),(440,288),(400,298),(360,286),(330,300),(304,310)])
# brows: thick, straight, falling at the outer ends
flat([(440,330),(456,314),(504,312),(560,324),(612,350),(606,364),(556,346),(504,338),(450,350)]); flat([(300,350),(312,328),(336,316),(376,316),(392,330),(388,346),(340,340),(314,350)])
# the sockets' shadow either side of the bridge
flat([(388,340),(396,356),(388,392),(380,424),(374,396),(372,366)]); flat([(446,346),(470,346),(462,366),(464,392),(450,410),(440,380)])
# eyes: open under a heavy lid, white either side, a line under each
for q in([(478,392),(492,370),(520,360),(552,368),(580,396),(566,390),(546,380),(520,374),(498,382)],[(316,392),(326,374),(346,364),(368,368),(384,388),(370,382),(348,377),(330,384)]): flat(q)
dot(521,384,15,14); dot(349,384,13,14); dot(526,379,4,4,0); dot(353,379,4,4,0)
line([(488,402),(520,409),(558,402)],5); line([(326,404),(350,410),(376,404)],5)
# nose: long bridge, broad tip, open nostrils
line([(376,420),(362,448),(348,478),(356,498)],8,255,5,4); flat([(358,494),(378,498),(398,510),(420,512),(440,502),(466,494),(474,480),(486,488),(478,508),(444,516),(424,526),(398,524),(374,514)]); line([(470,446),(488,466),(486,488)],8); line([(440,410),(450,440),(460,456)],6)
# mouth: level, a bow above and a full lip below; a small tuft
line([(500,486),(520,512),(526,540)],6)
flat([(330,560),(352,550),(384,542),(400,548),(418,542),(456,549),(500,556),(522,560),(500,566),(456,565),(418,562),(400,565),(380,562),(352,565)]); flat([(366,580),(404,588),(462,578),(440,596),(408,602),(382,595)]); line([(394,524),(398,534)],5)
fill([(390,622),(410,618),(430,622),(424,642),(411,656),(397,642)])
line([(372,668),(404,676),(440,668)],5)
# hollow cheek and jaw
flat([(690,478),(640,500),(604,532),(584,566),(588,584),(616,552),(654,526),(692,508)]); flat([(690,500),(650,560),(596,616),(520,662),(440,690),(388,692),(440,706),(456,760),(480,820),(530,850),(590,846),(650,820),(668,700),(676,580)])
# collar with its paisley, throat
flat([(260,810),(330,752),(400,712),(440,704),(454,800),(446,860),(390,950),(240,950)]); flat([(690,760),(650,850),(606,950),(720,950)])
def scroll(x,y,r,way=1): line([(x+way*r*(1-t/2.4)*math.cos(t*4.2+.6),y+r*(1-t/2.4)*math.sin(t*4.2+.6)) for t in np.linspace(0,2.1,15)],7,0,5,5)
line([(268,822),(334,768),(400,728),(436,722)],7,0,5,5); line([(436,722),(440,800),(430,860),(384,946)],7,0,5,5)
for x,y,r_,w_ in((392,776,24,1),(334,818,24,-1),(392,846,24,-1),(282,868,22,1),(338,896,24,1)): scroll(x,y,r_,w_)
line([(462,838),(500,872),(556,884),(612,866),(650,830)],11,255,8,8); line([(458,862),(500,898),(556,910),(616,890)],6,255,4,4); line([(520,924),(516,944)],7) # the tee's neck
# stubble: flecks along the jaw
rr=np.random.default_rng(4)
for _ in range(560):
    t=rr.uniform(0,1); x=408+t*230; y=np.interp(x,[408,440,520,600,640],[684,678,652,600,560])-rr.uniform(4,12+44*min(1,t*3));
    if rr.uniform()<.22: line([(x,y),(x+3,y+5),(x+5,y+11)],5,255,3,3)
for q,w in[([(648,290),(676,360),(692,440)],8),([(704,520),(688,600),(690,700),(676,800)],9),([(300,560),(318,640),(300,740)],8)]: line(q,w,0)
art=im.filter(ImageFilter.GaussianBlur(2.2*K))
x=milo.parse(gh2.read('ui/gen/sel_character.milo_ps2')); b=next(b for (c,n),b in zip(x.entries,x.bodies) if n=='char_locked.tex')[-(32+64+64*128//2):]
head,inks,px=b[:32],np.frombuffer(b[32:96],'u1').reshape(16,4),np.frombuffer(b[96:],'u1'); a=inks[np.stack([px&15,px>>4],1).reshape(128,64)][...,3].astype(float)
a[16:110,10:53]=np.asarray(art.resize((43,94),Image.LANCZOS)).astype(float)*109/255
i=np.abs(a[...,None]-inks[:,3].astype(float)).argmin(-1).reshape(-1,2); o=head+inks.tobytes()+(i[:,0]|i[:,1]<<4).astype('u1').tobytes(); assert head[:2]==b'\1\4' and len(o)==4192; open(TO,'wb').write(o)
Image.eval(art.resize((392,857)),lambda v:255-v).save(OUT+'card.png')
