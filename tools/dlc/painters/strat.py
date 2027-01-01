"""Stratocasters built from nothing, one body for them all: Hendrix's from Monterey, Harrison's Rocky, Billie Joe Armstrong's Blue, the colours of a Rock Band 4 mod, Tom Morello's
Arm the Homeless and the Heavy Metal Strats. Outlines and artwork traced from photos laid over one plan. python strat.py counts them"""
from shapes import *; import logos; from scipy.ndimage import distance_transform_edt,gaussian_filter
ART=os.path.dirname(os.path.abspath(__file__))+'/art/'; NUT,SADDLE=268,923.; fret=lambda n:NUT+655*(1-2**(-n/12)); xy=lambda s:[tuple(float(v) for v in p.split(',')) for p in s.split()]
BODY=xy('320,609.7 327,609.5 332,615 335,627 335.7,643 337.3,656.3 342.7,669 353.3,679.7 366.3,685.7 380.7,687.7 395,684 400,686 401,696 455,696 456,721 468,731 482.3,733.7 501.3,731.3 515,724 521,717.7 527,705.7 533,679.7 538.7,673.3 545.7,671.3 553.7,673 561,679 568.7,695 571.7,716.7 568.7,744.3 564.7,759.3 548.3,800.3 546.7,811.7 547.3,826.3 553,845.3 579.3,900.7 588.7,926.3 597,960 598.5,985 596,1009.3 586.3,1034.3 579,1045.7 565.7,1060 550,1070.3 537,1076.7 523.7,1081.7 503,1085.7 476.7,1087 428,1087.5 379,1086 353.3,1083.3 329.7,1077 305.3,1065 292.7,1056 282.3,1046 270,1028 264,1012 260.3,990.7 260,970.7 266.3,934.7 276.3,904.7 306.7,833.3 313,804.7 313,790.7 306.7,760 295.3,723 288.3,691 287,676.7 288,653.7 291.3,638.3 301,620 310.3,613')
MORELLO=xy('316,608.5 323.7,609.3 326.5,615 329,623.7 329.7,640.7 333.7,660.3 344.3,675.3 351,681 363,686.3 380.3,688.3 395,683.3 400,686 401,697 455,697 456,722 463.3,729.3 473.3,733.3 482.7,734.7 495.3,734 510,729 521.3,719 527.7,707.3 534.3,679.7 539.7,674 547,672 558,675.7 567,687.3 572.3,705.7 572,733.7 563.3,759.7 551.3,798 549,814 553.3,839.7 582.7,900.7 596,935 602,962 603.5,985 601,1015 592.7,1038.3 575.7,1061 555,1075 530.3,1084.7 500.3,1091 437.7,1093 402,1093.3 365.7,1091.3 340,1087.7 316.7,1081.3 290,1065 276,1051 267.7,1038.7 260.7,1021.3 257.3,1001 257,977 260.3,950 273,907.7 295.7,854.7 305.3,829.3 309.7,806.7 307.7,780.7 293.7,734.7 283,692 282.3,656.3 288,633.7 294.3,622.3 302.7,613.3')
METAL=xy('318,618 324,620 327.7,629 331.3,659.3 336.3,674.7 343,686.3 351,695 360.3,701 371.3,704.7 383,704.7 394,700.7 400,703 401,712 456,712 457.5,738 468,748.7 475,751.3 486,752.3 504,748 515.3,741.3 524,732 532,713.7 535.7,696.7 543,688 552,687.7 562.3,697.3 566.7,712 566,739.3 553.7,777.7 540,807.7 537.3,826 540,848.7 567.3,909.3 576,934 581.7,962.3 582,995 577.3,1013.7 563,1038 543,1055.7 522,1065 493,1071.3 460,1073.5 428,1073.5 392.3,1071.7 367.3,1068.3 336.7,1060.3 316,1050 299.3,1035.3 285.7,1015 277.7,984.3 278.7,949 291.3,899.7 309.7,853.3 320,821.3 321.3,806.7 317.3,777.7 299.7,727.3 290.7,684.7 293.3,649.3 300,632.3 307.3,624.3')
HEAD=xy('449.2,269 449.2,255 450.5,239.6 454.6,234.2 460.5,230.2 469.3,224.8 476,221.4 476.3,218.5 474.6,206 470.6,184.7 466.6,166 464,147 463.1,139 464,135 469.3,131 476,127 481.4,120.4 484.6,111 484.8,101.6 482.7,92.2 477.3,84.2 469.3,78.3 460,76.7 450.5,78.3 442.5,83.7 437.2,91 433,100.3 418.4,147 399.7,211.4 393,234.2 392,239.6 392.4,245 395.6,250.3 401,253.5 405,257.5 406.8,264 406.8,269')
STICK=xy('448.7,269 448.7,241 453.2,225 461.3,203.4 470.6,184.7 482.7,160.5 496.1,141.8 509.5,124.4 518.9,112.3 521.5,104.3 520.7,96.8 517,91 509.5,86.6 501.5,85.8 492,88.2 482.7,93.6 473.3,102 455.9,125.7 421,174 382.2,227.5 380.6,232.3 382.2,237 390.3,241 398.3,246.3 403.7,253 405.8,261 406,269')
POSTS=xy('407.2,227.5 414.1,203.4 421.6,179.6 428.6,155.2 436.1,130.3 443.6,105.6'); STICKPOSTS=xy('397.8,225.4 411.7,205.3 425.6,185.2 439.8,164.8 454,145.3 468.2,125')
GUARD=xy('401,711 392,707 384,704.5 378,705 374.5,709 373.5,713 374.5,722 378,740 380.5,760 380,780 377,800 371,822 363,842 355.5,862 351.5,880 351,898 354,910 361,921 370,928.5 380,931.5 392,932 470,932 487,933 500,938 515,947 530,958 545,968 557,975 567,977.5 575,976 581,971 583.5,964 583,952 579,935 572,913 562,890 553,870 545,852 538,836 533.5,822 532.5,812 534,800 538,785 546,765 553,748 558,732 560,716 558,702 554,690 550,683 547,681 544,684 540,695 536,706 530,717 521,727 510,735 497,741 484,743 472,741 463,736 457,731 455,715')
SCREWS=xy('382,712.6 464.5,744.6 549,694.8 542.5,755.8 376.7,816.7 359,869.7 376.3,923.3 473.5,925 535,853.6 559.5,906 571.4,966')
COILS=[((429,765),0),((428,827),0),((428.5,886.5),.155)]; BRIDGE=xy('390,917 466.5,917 467.5,932 475,935 475,961 389,961 389,918'); KNOBS=xy('484.3,896.8 525.4,919 560.6,950'); SLOT=xy('513.5,855.5 544,888')
turned=lambda P,at,a:[(at[0]+x*np.cos(a)-y*np.sin(a),at[1]+x*np.sin(a)+y*np.cos(a)) for x,y in P]; JACK=turned([(44*np.cos(t),17.5*np.sin(t)) for t in np.linspace(0,2*np.pi,15)[:-1]],(526,994),.63); CUP=turned([(-15,-9),(15,-9),(24,0),(15,9),(-15,9),(-18,0)],(526,994),.63)
FLOYD=[xy('380,0 481,0 481,45 467,46 467,92 390,92 390,46 380,45')]; floyd=lambda y:[(x,y+d) for x,d in FLOYD[0]]
DK,PR,EDGE,NUTB,TIP,BRASS,EDGE2=(404,232,428,256),(403,260,429,286),CREAM,BLACK,(360,352,390,370),(394,352,424,370),EXTRA # black, the buttons, the board's side, the nut, the switch's tip, the saddles, the headstock's side
MAPLE,AMBER,ROSE=(226,186,126),(206,142,66),(58,38,31); WHITE,MINT,BLK=(240,239,234),(222,236,218),(20,20,22)
def raised(M,P,lo,hi,g,bev=.05,rim=1.2): # a thing lying on the front, its sides too in the front picture's colours, a little in from its rim
    I,o=inset(P,bev/S); E,_=inset(P,rim); t=ears(P); N=len(P); at=lambda q:(g[0]+q[0]*g[2],g[1]+q[1]*g[2]); a=[M.v((X(q[0]),hi,Z(q[1])),(0,1,0),at(q)) for q in I]; [M.tri(*(a[i] for i in q)) for q in t]
    r=[[M.v((X(q[0]),y,Z(q[1])),(-o[k][0],n,-o[k][1]),at(E[k])) for k,q in enumerate(L)] for L,y,n in((I,hi,1.2),(P,hi-bev,.5),(P,lo,0))]
    for p,q in zip(r,r[1:]): [M.quad(p[k],p[(k+1)%N],q[(k+1)%N],q[k]) for k in range(N)]
# key: name, about, and what it is made of
D=dict(shape='strat',coat=(20,20,22),back=None,side=None,guard=WHITE,cover=WHITE,knob=WHITE,tip=WHITE,board='m',neck=MAPLE,head=None,pu='sss',metal=(206,207,212),logo='strat',ink=(24,20,18),rev=False,art=None,kind='plain',wear=0.,wood='ash')
def F(name,about,**k): return (name,about,dict(D,**k))
FINISH={
 'monterey':F('Monterey','Painted by hand, played once, set on fire.',art='monterey',board='r',back=(200,50,36),side=(200,50,36),neck=(218,172,106),cover=(246,246,244),knob=(244,243,238)),
 'rocky':F('Rocky','Day-glo paint, nail varnish and a quiet Beatle.',art='rocky',board='r',side=(112,178,196),back=(112,178,196),neck=(214,166,98),cover=None,knob=(232,222,196),guard=(226,220,196),headart='rocky_head',logo=None,tip=(236,232,214)),
 'blue94':F('Blue, 1994','A hand-me-down covered in stickers, just before the whole world heard it.',art='blue94',side=(163,200,216),back=(163,200,216),logo='fern',pu='ssj',guard=(232,226,232),cover=(240,238,238)),
 'bluenow':F('Blue, Today','Thirty years of stickers on top of the stickers.',art='blue_now',side=(132,190,194),back=(132,190,194),logo='fern',pu='ssj',guard=(228,216,220),cover=(236,230,226),knob=(232,226,214),neck=(222,178,112)),
 'homeless':F('Arm the Homeless','Four hippos, one message, a neck that cost less than the strings.',shape='morello',art='homeless',side=(128,164,182),back=(138,172,190),board='r',neck=(214,166,98),head=(13,13,14),metal=(34,34,37),pu='ee',logo=None,knob=BLK,tip=BLK),
 'hm_pink':F('Flash Pink','Louder than the amp, and the amp goes to eleven.',coat=(250,62,140),under=(244,120,178)),
 'hm_yellow':F('Frozen Yellow','Caution tape with twenty-four frets.',coat=(232,240,62),under=(232,240,62)),
 'hm_blue':F('Ice Blue','Cool to the touch until the solo starts.',coat=(150,238,238),board='r',under=(120,220,226)),
 'hm_white':F('Bright White','Hairspray not included.',coat=(244,245,246),board='r',under=(200,202,206)),
 'hm_black':F('Black','Spandex optional. Divebombs mandatory.',coat=(15,15,17),under=(214,40,52)),
 'sc_black':F('Black','Goes with everything, mostly amplifiers.'),
 'sc_blackrose':F('Black, Rosewood','The same black, with a darker neck to lean on.',board='r'),
 'sc_chrome':F('Chrome','Check your hair in it between songs.',kind='chrome',coat=(196,200,208),guard=(214,217,222),cover=BLK,knob=BLK,tip=BLK),
 'sc_worn':F('Distressed Paint','Every chip has a story. Most are about doorways.',coat=(96,164,176),wear=1.,guard=(232,228,208),cover=(234,228,206),knob=(234,228,206),neck=AMBER),
 'sc_wornash':F('Distressed Natural Ash','Plain wood, hard miles.',kind='wood',coat=(214,170,112),wear=.6,guard=BLK,cover=BLK,knob=BLK,tip=BLK,neck=AMBER),
 'sc_wornflame':F('Distressed Flame Maple','Tiger stripes that have seen some things.',kind='wood',wood='flame',coat=(204,126,56),wear=.6,guard=(234,228,206),cover=(234,228,206),knob=(234,228,206),neck=AMBER),
 'sc_wornburst':F('Distressed Sunburst Tone','The sun went down on this one years ago.',kind='burst',coat=(222,158,74),mid=(136,48,20),edge=(28,16,12),wear=.9,guard=(232,228,208),cover=(234,228,206),knob=(234,228,206),board='r',neck=AMBER),
 'sc_wornburst2':F('Distressed Tone Sunburst','Two tones, both of them tired.',kind='burst',coat=(216,164,84),mid=(150,86,36),edge=(44,26,16),wear=.9,guard=BLK,cover=(234,228,206),knob=(234,228,206),neck=AMBER),
 'sc_excalibur':F('Excalibur','It will be mine. Oh yes, it will be mine.',coat=(243,241,232),board='r',neck=AMBER),
 'sc_ferrari':F('Ferrari Red','Zero to sixty in one power chord.',coat=(214,16,22),guard=BLK,board='r'),
 'sc_fiesta':F('Fiesta Red','A beach color for a guitar that never learned to swim.',coat=(226,70,52),board='r'),
 'sc_flame':F('Flame Maple','The stripes move when you do.',kind='wood',wood='flame',coat=(214,142,62)),
 'sc_glass':F('Glass','Nothing to hide, except fingerprints.',kind='glass',coat=(176,198,206),guard=(206,220,226),cover=(236,240,242),knob=(226,232,236)),
 'sc_surf':F('Greensurf','Salt water, spring reverb, repeat.',coat=(150,208,176),guard=MINT,cover=(238,238,228),knob=(238,238,228)),
 'sc_gun':F('Gun Finish','Blued like an old revolver.',kind='metal',coat=(70,76,88),guard=BLK,cover=BLK,knob=BLK,tip=BLK,metal=(72,74,80)),
 'sc_placid':F('Japan Lake Placid','Matching headstock, straight off the boat from Japan.',kind='metal',coat=(36,98,170),head=(36,98,170),ink=(232,232,228),board='r'),
 'sc_izabella':F('Izabella','Strung upside down for a left hand that changed everything.',coat=(240,235,216),rev=True),
 'sc_izabellar':F('Izabella, Right-Handed','The Woodstock white, the right way up for the rest of us.',coat=(240,235,216)),
 'sc_ash':F('Natural Ash','No paint. Just a tree with good taste.',kind='wood',coat=(222,182,126)),
 'sc_neon':F('Neon Green','Visible from the cheap seats, and possibly from orbit.',coat=(104,240,44),guard=BLK,board='r'),
 'sc_orion':F('Orion','Deep purple, deeper space.',kind='metal',coat=(88,42,150),board='r'),
 'sc_orioncamo':F('Orion Camo','Earned the hard way, then painted on everything.',kind='orion',coat=(110,50,170),board='r',guard=None,cover=None,knob=(40,24,66),tip=(220,90,210),headart='orion',logo=None,metal=(120,96,150)),
 'sc_red':F('Solid Red','Fire engine, minus the ladder.',coat=(200,18,28)),
 'sc_gold':F('Solid Gold','Worth its weight, if you do not ask anyone to weigh it.',kind='metal',coat=(206,164,72),metal=(212,172,88)),
 'sc_wornsparkle':F('Distressed Sparkle','A disco ball that fell down the stairs.',kind='sparkle',coat=(150,154,164),wear=.9,neck=AMBER),
 'sc_sparkle':F('Sparkle Red','Ten thousand tiny spotlights.',kind='sparkle',coat=(196,20,34)),
 'sc_starburst':F('Starburst','Goes off in the middle and never quite stops.',kind='burst',coat=(255,222,70),mid=(244,104,24),edge=(176,16,34),guard=BLK,cover=BLK,knob=BLK,tip=BLK),
 'sc_sunburst':F('Sunburst','Three colors, seventy years, still working.',kind='burst',coat=(232,166,66),mid=(166,46,20),edge=(18,12,11)),
 'sc_white':F('All White','White on white on white. Wash your hands first.',coat=(244,244,242),head=(244,244,242)),
 'sc_sonic':F('Sonic Blue','The color of a 1960 sky and the cars under it.',coat=(128,186,204),board='r'),
 'sc_blue':F('Metallic Blue','Deep enough to lose a pick in.',kind='metal',coat=(22,26,142),board='r'),
 'sc_cherry':F('Cherry Sunburst','Sweet in the middle, darker round the edges.',kind='burst',coat=(238,160,62),mid=(218,62,22),edge=(104,10,22),fing=(186,124,62)),
 'sc_rallye':F('Rallye Orange','Numbers on the doors optional.',coat=(226,58,22),guard=MINT,cover=(238,238,228),knob=(238,238,228),fing=(186,124,62)),
 'sc_blackmetal':F('Black Metallic','Black, until the lights hit it.',kind='metal',coat=(28,28,35),guard=(122,108,86),speck=True,cover=BLK,knob=BLK,tip=BLK,metal=(34,34,37),board='r'),
}
for k in [k for k in FINISH if k.startswith('sc_')]: FINISH['hss_'+k[3:]]=(*FINISH[k][:2],dict(FINISH[k][2],pu='ssh')) # the same paints again, a humbucker at the bridge
HM=dict(shape='metal',pu='hm',metal=(28,28,31),knob=BLK,tip=BLK,head=(13,13,14),logo='hm',neck=(222,182,120))
for k in FINISH:
    if k.startswith('hm_'): FINISH[k][2].update(HM)
SHAPE={'strat':NS(body=BODY,end=742,frets=21,knobs=KNOBS,w=(20.8,27.7)),'morello':NS(body=MORELLO,end=748,frets=22,knobs=xy('507,892 537,923 563,962'),w=(21.3,28)),'metal':NS(body=METAL,end=764.5,frets=24,knobs=xy('499.5,886 511.5,931 525,976.5'),w=(20.8,29))}
def setup(what):
    o=NS(**FINISH[what][2]); o.__dict__.update(SHAPE[o.shape].__dict__); o.name=what; o.stick=o.shape=='morello'; o.headp=STICK if o.stick else HEAD; o.posts=STICKPOSTS if o.stick else POSTS
    if o.rev: f=lambda P:[(856-x,y) for x,y in P]; o.headp=f(o.headp)[::-1]; o.posts=f(o.posts)
    o.FR,o.BK,o.HF,o.HB=fit(o.body,FRONT),fit(o.body,REAR),fit(o.headp,FACE1),fit(o.headp,FACE2); o.lock=o.shape!='strat'; o.top=.20; m=-1 if o.rev else 1
    o.script=None if o.logo is None or o.logo=='hm' else logos.Patch((428+m*35.5,181.5),(-.11*m,-1),94,19,(360,372,512,424))
    if o.logo=='hm': o.script=logos.Patch((449,188),(-.12,-1),88,30,(360,372,512,424))
    return o
def peg(M,p,b,h,size=1.): # a post at p; a flat oval button at b
    (x,y),(bx,by)=p,b; s=-1 if bx<x else 1; drum(M,x,y,.22,h-.02,h+.08,8,MET,MET,1); drum(M,x,y,.12,h+.08,h+.42,5,MET,MET,.9); yb=h-.26; tube(M,[(X(x+s*5),yb,Z(y)),(X(bx-s*5*size),yb,Z(by))],.07,MET,3); A=np.linspace(0,2*np.pi,9)[:-1]; E=[(bx+7.2*size*np.cos(a),by+9.2*size*np.sin(a)) for a in A]; u=lambda q,k:(PR[0]+13+(q[0]-bx)*k,PR[1]+13+(q[1]-by)*k)
    for up in(1,-1): r=[M.v((X(q[0]),yb+up*.13,Z(q[1])),(0,up,0),u(q,1.1)) for q in E]; [M.tri(r[0],r[i],r[i+1]) for i in range(1,7)]
    r=[[M.v((X(q[0]),yb+e*.13,Z(q[1])),(-np.cos(a),0,-np.sin(a)),u(q,.8)) for q,a in zip(E,A)] for e in(1,-1)]; [M.quad(r[0][k],r[0][(k+1)%8],r[1][(k+1)%8],r[1][k]) for k in range(8)]
def coil(at,a,w=72,h=19.5,n=5): x,y=at; return turned([(p-x,q-y) for p,q in pill(x,y,w,h,n)],at,a)
def humbucker(M,x0,y0,x1,y1,pic=PU): # its frame and two bobbins standing in it
    box(M,x0,y0,x1,y1,-.02,.17,pic,taper=.03,side=DK); at=lambda q:(pic[0]+(q[0]-x0)/(x1-x0)*(pic[2]-pic[0]),pic[1]+(q[1]-y0)/(y1-y0)*(pic[3]-pic[1])); h=y1-y0
    for r in(.30,.70):
        P=pill((x0+x1)/2,y0+h*r,(x1-x0)*.735,h*.36,4); t=ears(P); _,o=inset(P,.1); I=inset(P,.8)[0]; a=[M.v((X(q[0]),.42,Z(q[1])),(0,1,0),at(q)) for q in I]; [M.tri(*(a[i] for i in q)) for q in t]
        R=[[M.v((X(q[0]),y,Z(q[1])),(-o[k][0],n,-o[k][1]),mid(DK)) for k,q in enumerate(L)] for L,y,n in((I,.42,1),(P,.15,0))]; [M.quad(R[0][k],R[0][(k+1)%len(P)],R[1][(k+1)%len(P)],R[1][k]) for k in range(len(P))]
def emg(M,x0,y0,x1,y1): box(M,x0,y0,x1,y1,-.02,.16,PU,taper=.03,side=DK); a,b=.115,.08; w,h=x1-x0,y1-y0; u=lambda a,b:(PU[0]+a*120,PU[1]+b*60); box(M,x0+w*a,y0+h*b,x1-w*a,y1-h*b,.13,.38,(*u(a,b),*u(1-a,1-b)),taper=.05,side=DK)
def arm(M,A,col=MET,r=.075): BARS and tube(M,[(X(a),h,Z(b)) for a,b,h in A],[r]*len(A),col,5)
def socketed(M,o,x=428): # a Floyd Rose: its plate, its saddles, their clamps behind
    y={'morello':912,'metal':904}[o.shape]; raised(M,floyd(y),-.02,.15,o.FR); [drum(M,x+d,y+7,.20,.14,.30,6,MET,DK,.9) for d in(-37,42)]
    for i in range(6): a=x+(i/5-.5)*53; box(M,a-4.4,y+12,a+4.4,y+47,.13,lambda q:.60-.006*(q-y-12),TP,taper=.03,side=DK); box(M,a-3,y+47,a+3,y+80,.13,.34,TP,taper=.02,side=DK); drum(M,a,y+68,.155,.3,.55,6,MET,DK,.95)
    arm(M,[(471,y+28,.15),(472,y+24,.86),(478,y-10,1.02),(486,y-60,1.0),(488,y-100,.9)])
def model(what='sc_black'):
    o=setup(what); M=Mesh(); C={}; mark=lambda n:C.__setitem__(n,len(M.f)-sum(C.values())); g=o.FR; top=lambda y:o.top
    slab(M,o.body,lambda y:0,lambda y:-1.62,g,o.BK,.15,[(0,SIDE)]); mark('body'); slab(M,o.headp,top,lambda y:o.top-.50,o.HF,o.HB,.05,[(0,EDGE2)]); mark('headstock'); neck(M,*o.w,NUT,o.end,EDGE); mark('neck')
    if o.lock:
        box(M,428-20.8,NUT-13,428+20.8,NUT,.1,.66,DK,taper=.02); [box(M,428+d-6,NUT-12,428+d+6,NUT-1,.6,.84,DK,taper=.03) for d in(-14,0,14)]; [drum(M,428+d,NUT-6.5,.13,.8,.92,6,MET,DK,1) for d in(-14,0,14)]; box(M,428-22 if not o.stick else 405,NUT-32,428+22 if not o.stick else 451,NUT-28,.2,.46,DK,taper=.02)
    else: box(M,428-o.w[0],NUT-5,428+o.w[0],NUT+1,.1,.68,NUTB,taper=.03); x=442.5 if not o.rev else 413.5; box(M,x-6,191,x+6,195,o.top,.5,MET,taper=.03)
    if o.script: o.script.lay(M,o.script.within([tuple(p) for p in rng(o.headp,1)]),lambda y:o.top+.02)
    mark('nut and name'); m=-1 if o.rev else 1; d=(-13.5,-17) if o.stick else (-19.6,-10.5)
    for x,y in o.posts: peg(M,(x,y),(x+m*d[0],y+d[1]),o.top,.92)
    mark('tuners'); base=0.
    if o.shape=='strat': raised(M,GUARD,-.02,.085,g); base=.08; mark('guard')
    if o.pu in('sss','ssh','ssj','hm'):
        L=COILS if o.pu=='sss' else COILS[:2]
        if o.pu=='hm': L=[((427,784),0),((427,825),0)]
        for at,a in L: raised(M,coil(at,a,*((84,19) if o.pu=='hm' else ())),base-.05,base+(.27 if o.pu!='hm' else .34),g,.06,2.2)
        if o.pu=='ssh': humbucker(M,388,867,469,908)
        if o.pu=='ssj':
            n=len(M.p); humbucker(M,389,865,469,906)
            for k in range(n,len(M.p)): x,y,z=M.p[k]; c0,c1=X(429),Z(885.5); s_,c_=np.sin(-.13),np.cos(.13); M.p[k]=(c0+(x-c0)*c_-(z-c1)*s_,y+.06,c1+(x-c0)*s_+(z-c1)*c_)
        if o.pu=='hm': humbucker(M,382,851,473,896)
    if o.pu=='ee': emg(M,380,751,475.5,800); emg(M,380,859,475.5,908)
    mark('pickups')
    if o.lock: socketed(M,o)
    else:
        raised(M,BRIDGE,-.02,.15,g,.03)
        for i in range(6): x=428.5+(i/5-.5)*54; box(M,x-4.6,SADDLE+6,x+4.6,SADDLE+35,.14,lambda y:.60-.011*(y-SADDLE-6),TP,taper=.03,side=BRASS)
        A=[(467,949,.12),(468,945,.80),(474,915,1.02),(480,872,1.02),(482,846,.94)]; arm(M,A,MET,.07); BARS and tube(M,[(X(a),h,Z(b)) for a,b,h in((481.6,850,.95),(483,826,.88))],[.11,.10],TIP,5)
        raised(M,JACK,-.02,.06,g,.03); mark('jack')
    mark('tremolo'); hi=.48+base
    for x,y in o.knobs: drum(M,x,y,.52 if not o.lock else .50,base-.02,base+.14,14,KN,KS,.86); drum(M,x,y,.42,base+.14,hi,12,KN,KS,.90)
    if o.shape=='strat': x,y=529,871; tube(M,[(X(x),.05,Z(y)),(X(x+2),.42,Z(y+3)),(X(x+3),.66,Z(y+5))],[.06,.13,.10],TIP,5)
    if o.shape=='metal': x,y=528.5,889; tube(M,[(X(x),.0,Z(y)),(X(x+3),.55,Z(y+5))],[.08,.12],DK,5); drum(M,540,958,.24,-.02,.08,8,MET,MET,.9); tube(M,[(X(540),.05,Z(958)),(X(541),.42,Z(962))],[.06,.08],MET,4)
    if o.shape=='morello': drum(M,538.5,740,.30,-.02,.08,10,MET,MET,.9); tube(M,[(X(538.5),.05,Z(740)),(X(548),.52,Z(738))],[.07,.13],DK,5)
    mark('knobs and switch'); tx,ty=min(o.body,key=lambda p:p[1]); by=max(p[1] for p in o.body)
    for (x,y),(dx,dy) in(((tx,ty+1),(-.25,-.97)),((428,by-1),(0,1))): tube(M,[(X(x+dx*d),-.8,Z(y+dy*d)) for d in(0,6,7,10)],[.10,.10,.23,.23],MET,5)
    mark('strap buttons'); return done(M,C)
def strings(what='sc_black'):
    o=setup(what); L=[]; s=27 if o.shape!='metal' else 26.5; b0={'strat':SADDLE+8,'morello':926,'metal':918}[o.shape]
    for i in range(6):
        a=(i/5-.5)*2; w=.045-.005*i; n=(X(428+a*17),.76,Z(NUT)); b=(X(428.5+a*s),.76,Z(b0)); t=(X(428.5+a*s),.40,Z(b0+13)); x,y=o.posts[5-i if o.rev else i]; L+=[(n,b,w),(b,t,w),(n,(X(x),o.top+.32,Z(y)),w)]
    return L
# --- paint
def noise(shape,s,seed): h,w=shape; r=np.random.default_rng(seed); v=gaussian_filter(r.normal(0,1,(h//3+1,w//3+1)),s); return np.asarray(Image.fromarray((v/v.std()).astype('f4')).resize((w,h),Image.BICUBIC))
def grain(shape,col,kind='ash',seed=3): # wood, its grain down the plan
    one=np.ones((*shape,3),'f4')*c(*col); a=noise(shape,(60,1.1),seed); b=noise(shape,(90,5),seed+1); z=noise(shape,(40,14),seed+2); f=1+.045*a+.035*b
    if kind=='ash': u=np.indices(shape)[1]/K; f-=.20*np.clip(np.sin((u+7*z)*.62)-.72,0,1)+.05*np.clip(a-.9,0,1)
    if kind=='flame': y=np.indices(shape)[0]/K; w=noise(shape,(16,9),seed+3); f=1+.02*a+.24*np.sin(y*.62+2.2*w+.9*z)*(.7+.3*noise(shape,(10,6),seed+5)).clip(.2,1.2)
    return one*f[...,None]*(1+.03*b[...,None]*c(255,200,120))
def sparkle(shape,col,seed=4,k=1.,deep=.30):
    r=np.random.default_rng(seed); n=gaussian_filter(r.normal(0,1,shape),1.5); n/=n.std(); m=gaussian_filter(r.normal(0,1,shape),1.9); m/=m.std(); f=np.ones((*shape,3),'f4')*c(*col)*(1.08-deep+deep*n)[...,None]; return f+(np.clip(n-1.5,0,1)*.9*k)[...,None]*np.stack([.9+.2*m,.92+0*m,.9-.2*m],-1)
def orion(shape,seed=11): # drifting blots, violet to pink over night
    L=[noise(shape,(11,13),seed+i) for i in range(4)]; f=np.ones((*shape,3),'f4')*c(58,26,110)
    for n,t,col in((L[0],.25,(116,44,176)),(L[1],.55,(206,72,196)),(L[2],.75,(70,120,214)),(L[3],.85,(24,12,44)),(L[0]*.6-L[2]*.8,1.15,(246,176,232))): f=mix(f,c(*col),np.clip((n-t)*9,0,1))
    return f
def art(name,x0=250,y0=600,q=2): # a picture of the plan, laid where it belongs on the paper
    im=Image.open(ART+name+'.png').convert('RGB'); w,h=im.size; a=np.asarray(im.resize((w*K//q,h*K//q),Image.LANCZOS)).astype('f4')/255; f=np.zeros((CH*K,CW*K,3),'f4'); iy,ix=np.clip(np.arange(CH*K)+(OY-y0)*K,0,a.shape[0]-1),np.clip(np.arange(CW*K)+(OX-x0)*K,0,a.shape[1]-1); return a[iy][:,ix]
def chipped(P,amount,seed=8,body=True): # where the paint is gone, and where the undercoat shows round it
    sh=(CH*K,CW*K); d=np.minimum(distance_transform_edt(poly(P,.1)>.5)/K,60); n=noise(sh,(7,7),seed)*.55+noise(sh,(2.4,2.4),seed+1)*.38; gx,gy=grid(); e=np.exp(-d/4.5)*1.9+np.exp(-d/26)*.35
    if body: e+=1.9*np.exp(-(((gx-292)/26)**2+((gy-985)/78)**2))+1.1*np.exp(-(((gx-566)/26)**2+((gy-1010)/60)**2))+.9*np.exp(-(((gx-548)/16)**2+((gy-690)/30)**2))
    v=e+n*.75-(2.15-.55*amount); return np.clip(v*9,0,1),np.clip((v+.13)*9,0,1)
def coat(o,P,body=True):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); col=c(*o.coat); n1=rough(1,(9,.6),(24,.4)); u=gx*.55+gy*.35; sheen=np.exp(-((u-585+5*n1)/34)**2)+.5*np.exp(-((u-500+4*n1)/12)**2); d=distance_transform_edt(poly(P,.1)>.5)/K; edge=np.clip(1-d/8,0,1)
    if o.kind=='plain': f=one*col*(1-.10*edge)[...,None]+(.05*sheen)[...,None]
    if o.kind=='wood': f=grain(sh,o.coat,o.wood)*(1-.16*np.clip(1-d/14,0,1))[...,None]+(.04*sheen)[...,None]
    if o.kind=='metal': r=np.random.default_rng(6); dust=gaussian_filter(r.normal(0,1,sh),.8)*2.2; f=one*col*(1+.05*dust+.05*n1+.20*sheen-.28*np.clip(1-d/26,0,1))[...,None]+(.05*sheen)[...,None]
    if o.kind=='chrome': v=.5+.5*np.sin(u*.030+.9*noise(sh,(40,30),2)+.5*np.sin(gy*.017)); f=mix(one*c(74,80,92),one*c(244,247,252),np.clip(v*1.25-.1,0,1)); f=mix(f,c(40,44,54),np.clip(1-abs(v-.42)/.05,0,1)*.6); f=mix(f,c(250,251,253),np.clip(1-d/4,0,1)*.6)
    if o.kind=='glass': v=noise(sh,(50,26),3); f=one*col*(.86+.07*v)[...,None]; f=mix(f,c(112,140,152),np.exp(-((d-12)/3.)**2)*.55); f=mix(f,c(232,244,248),np.exp(-((d-6)/2.2)**2)*.7); f=mix(f,c(238,247,250),np.clip(sheen,0,1)*.5)
    if o.kind=='sparkle': f=sparkle(sh,o.coat)+(.06*sheen)[...,None]
    if o.kind=='orion': f=orion(sh)
    if o.kind=='burst':
        m=gaussian_filter(np.minimum(d,90),9); w=grain(sh,o.coat,'ash'); t=np.clip((m-34)/34,0,1); t=t*t*(3-2*t); f=mix(mix(w,w*.25+.75*c(*o.mid),.9*np.ones(sh)),w,t); s=np.clip((m-9)/20,0,1); s=s*s*(3-2*s); f=mix(one*c(*o.edge),f,s)+(.045*sheen)[...,None]
    if o.art: f=art(o.art)*(1+.0*n1)[...,None]
    if o.wear:
        bare,ring=chipped(P,o.wear,body=body); wood=grain(sh,(206,160,104) if o.kind!='wood' else tuple(v*.62 for v in o.coat),'ash',21); f=mix(f,f*.55 if o.kind=='wood' else one*c(222,210,180)*.8,ring); f=mix(f,wood*(.92+.05*n1)[...,None],bare if o.kind!='wood' else bare*.75)
    return f
def holes(f,L,r=2.3,col=(196,197,202)): f=mix(f,f*.55,dots(L,r+1,.4)); f=mix(f,c(*col),dots(L,r)); return mix(f,c(60,60,64),dots(L,r*.4))
def front(o):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); f=coat(o,o.body); metal=lambda col:one*c(*col)*(1.0+.10*np.sin(gx*.09+gy*.05))[...,None]
    sd=lambda Ps,dx=1.8,dy=3,b=1.8:layer(lambda q,p:[q.polygon(p([(x+dx,y+dy) for x,y in P]),fill=255) for P in Ps],b); ring=lambda P,w=1.2:np.clip(poly(P,.2)-poly(rng(P,w),.2),0,1); rect=lambda a,b,d,e:[(a,b),(d,b),(d,e),(a,e)]
    if o.shape=='strat':
        if o.guard and not o.art: f=mix(f,f*.4,sd([GUARD],1,1.6,1.)*.6); f=mix(f,one*c(*o.guard)*(1+.02*noise(sh,(30,30),5))[...,None] if o.kind!='chrome' else f*.25+.75*c(*o.guard),poly(GUARD,.2)); dark=sum(o.guard)<200; f=mix(f,c(70,70,74) if dark else c(*[v*.62 for v in o.guard]),ring(GUARD,1.1)*.9); f=mix(f,np.clip(one*c(*o.guard)*(1+.30*noise(sh,(.9,.9),12))[...,None],0,1),poly(rng(GUARD,1.1),.2)) if getattr(o,'speck',0) else f
        elif o.name=='monterey': f=mix(f,c(30,29,28),ring(GUARD,1.)*.85)
        elif o.name.startswith('blue'): f=mix(f,c(96,84,90),ring(GUARD,1.)*.6)
        elif not o.guard: f=mix(f,c(20,10,36),ring(GUARD,1.3)*.9)
        if o.name!='rocky': f=mix(f,f*.5,sd([coil(a,t) for a,t in COILS[:2 if o.pu!='sss' else 3]]+[BRIDGE,JACK],1.6,2.6,1.4)*.55)
        else: f=mix(f,f*.5,sd([BRIDGE,JACK],1.6,2.6,1.4)*.55)
        rust=(176,150,120) if o.wear or o.name=='bluenow' else (198,199,204); f=holes(f,SCREWS,2.3,rust); f=mix(f,c(14,14,15),layer(lambda q,p:q.line(p([(516.5,859),(541,885)]),fill=255,width=int(2.2*K)),.2)); f=holes(f,[(513.5,855.5),(544,888)],2.2)
        for (at,t) in COILS[:2 if o.pu!='sss' else 3]:
            P=coil(at,t)
            if o.cover: f=mix(f,one*c(*o.cover),poly([tuple(p) for p in inset(P,-.6)[0]],.1)); f=mix(f,one*c(*o.cover)*.80 if sum(o.cover)>200 else one*c(58,58,62),ring(P,1.6))
            f=mix(f,c(96,96,98) if not o.cover or sum(o.cover)>200 else c(160,160,164),dots(turned([((i/5-.5)*54,0) for i in range(6)],at,t),2.9)); f=mix(f,c(178,178,182),dots(turned([((i/5-.5)*54-.6,-.6) for i in range(6)],at,t),1.6)); f=holes(f,turned([(-40,0),(40,0)],at,t),1.9)
        m=metal(o.metal); f=mix(f,m,poly(BRIDGE,.2)); f=mix(f,m*1.25,ring(BRIDGE,1.)*.6); f=mix(f,one*c(36,36,38),layer(lambda q,p:q.rectangle(p([(398,928),(459,958)]),fill=255),.6)*.85); f=holes(f,[(428.5+(i/5-.5)*54,921.5) for i in range(6)],2.2); f=mix(f,c(10,10,11),dots([(466.5,949)],3.4))
        f=mix(f,m,poly(JACK,.2)); f=mix(f,m*1.2,ring(JACK,1.1)*.6); f=mix(f,c(46,47,51),poly(CUP,.9)); f=mix(f,c(226,228,232),poly(turned([(2,-7),(14,-7),(20,0),(14,2),(2,2)],(526,994),.63),.9)*.8); f=mix(f,c(8,8,9),dots(turned([(-8,0)],(526,994),.63),4.2)); f=mix(f,c(190,190,194),np.clip(dots(turned([(-8,0)],(526,994),.63),5.4)-dots(turned([(-8,0)],(526,994),.63),4.2),0,1)); f=holes(f,turned([(-38,0),(38,0)],(526,994),.63),2.2)
    else:
        y={'morello':912,'metal':904}[o.shape]; B={'morello':[rect(380,751,475.5,800),rect(380,859,475.5,908)],'metal':[rect(382,851,473,896)]+[coil((427,a),0,84,19) for a in(784,825)]}[o.shape]
        f=mix(f,f*.35,sd(B+[floyd(y)]+[[(x+13*np.cos(t),q+13*np.sin(t)) for t in np.linspace(0,6.2,16)] for x,q in o.knobs],1.8,3,1.8)*.8)
        if o.shape=='metal':
            f=mix(f,f*.45,np.clip(poly([tuple(p) for p in inset(floyd(y),-2)[0]],.4),0,1)*.6)
            for a in(784,825):
                P=coil((427,a),0,84,19); f=mix(f,one*c(18,18,20),poly([tuple(p) for p in inset(P,-.6)[0]],.1)); f=mix(f,c(62,62,66),ring(P,1.3)); f=mix(f,c(150,148,142),dots([(427+(i/5-.5)*54,a) for i in range(6)],3)); f=holes(f,[(390,a),(464,a)],1.6,(70,70,74))
            f=mix(f,c(10,10,11),layer(lambda q,p:q.line(p([(521,874),(536,904)]),fill=255,width=int(2.6*K)),.2)); f=holes(f,[(518,868.5),(539,905.5)],2.4,(60,60,64))
        P=floyd(y); f=mix(f,one*c(21,21,23),poly(P,.2)); f=mix(f,c(70,70,75),ring(P,1.)*.9); f=mix(f,c(7,7,8),layer(lambda q,p:q.rectangle(p([(396,y+10),(461,y+88)]),fill=255),.5)); f=mix(f,c(8,8,9),dots([(471.5,y+28)],4.4)); f=mix(f,c(80,80,85),np.clip(dots([(471.5,y+28)],5.6)-dots([(471.5,y+28)],4.4),0,1))
    return f
def rear(o):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); b=coat(NS(**{**o.__dict__,'art':None,'coat':o.back,'kind':'plain'}),o.body) if o.back else coat(o,o.body); dark=o.lock or sum(o.metal)<150 or (o.guard and sum(o.guard)<200)
    col=(18,18,20) if dark else (o.guard or (64,34,110)); y0=836 if not o.shape=='metal' else 832; P=[(388,y0),(468,y0),(468,y0+118),(388,y0+118)]
    def lid(b,P,col,scr): b=mix(b,b*.45,poly([tuple(p) for p in inset(P,-1.3)[0]],.5)); b=mix(b,one*c(*col),poly(P,.3)); b=mix(b,c(74,74,78) if sum(col)<200 else c(*[v*.7 for v in col]),np.clip(poly(P,.2)-poly(rng(P,1.),.2),0,1)*.8); return holes(b,scr,2.1)
    b=lid(b,P,col,[(x,y) for x in(392,464) for y in(y0+5,y0+59,y0+113)]); b=mix(b,c(12,12,13),layer(lambda q,p:[q.ellipse(p([(428+(i/5-.5)*52-3.6,y0+86),(428+(i/5-.5)*52+3.6,y0+93)]),fill=255) for i in range(6)],.2)*(0 if o.lock else 1))
    if o.lock: Q=[(492,850),(516,850),(548,930),(560,975),(540,996),(512,990),(498,940)]; b=lid(b,Q,(18,18,20),[(499,857),(513,856),(546,975),(516,982)])
    n=[(403,700),(453,700),(453,744),(403,744)] if o.shape!='metal' else [(403,716),(453,716),(453,762),(403,762)]; return lid(b,n,o.metal,[(x+a,y+e) for (x,y),(a,e) in zip(n,((6,6),(-6,6),(-6,-6),(6,-6)))])
ground=lambda o:c(*(o.head or tuple(v*.985 for v in o.neck)))
def heads(o):
    gx,gy=grid(); sh=gx.shape; one=np.ones((*sh,3),'f4'); d=distance_transform_edt(poly(o.headp,.1)>.5)/K; wood=grain(sh,o.neck,'maple',31)*(1-.10*np.clip(1-d/6,0,1))[...,None]; h=wood.copy()
    if o.head: h=one*c(*o.head)+(.04*np.exp(-((gx*.5+gy*.4-290)/12)**2))[...,None]
    if o.head and o.kind=='metal': h=coat(o,o.headp,False)
    if getattr(o,'headart',None)=='rocky_head': h=art('rocky_head',380,60,4)
    if getattr(o,'headart',None)=='orion': h=orion(sh,17)
    if o.script: m=layer(lambda q,p:q.polygon(p([tuple(v) for v in logos.Patch(o.script.m,o.script.a,o.script.r[0]*2+5,o.script.r[1]*2+5,o.script.B).corners()]),fill=255),2.2); h=mix(h,one*ground(o),np.clip(m*1.5,0,1))
    if o.wear: h=mix(h,h*.72,chipped(o.headp,.4,30,False)[0]*.6*(1-(np.clip(m*1.5,0,1) if o.script else 0)))
    hb=wood.copy() if o.shape!='morello' else wood.copy(); col=c(58,58,62) if o.lock else c(*o.metal); h=mix(h,h*.4,dots(o.posts,7.6,.8)*.7); h=mix(h,col*.9,np.clip(dots(o.posts,7.0)-dots(o.posts,5.6),0,1)); hb=mix(hb,hb*.5,layer(lambda q,p:[q.rounded_rectangle(p([(x-8,y-8),(x+8,y+9)]),12,fill=255) for x,y in o.posts],.6)); hb=mix(hb,one*col,layer(lambda q,p:[q.rounded_rectangle(p([(x-7,y-7.4),(x+7,y+7.4)]),10,fill=255) for x,y in o.posts],.3)); hb=mix(hb,col*.6,np.clip(dots(o.posts,4.4)-dots(o.posts,3.4),0,1)); return h,hb
SERIF='C:/Windows/Fonts/timesbi.ttf'; SANS='C:/Windows/Fonts/arial.ttf'
def lettering(o,sheet): # the maker's name along the head, in the corner kept for it
    if o.script is None: return
    def draw(d,w,h,im):
        g=tuple(int(round(v*255)) for v in ground(o)); d.rectangle((0,0,w,h),fill=g); z=o.script.k*8; cx,cy=w/2,h/2
        if o.logo=='hm':
            p=lambda P:[(cx+(x-50)*.88*z,cy+(y-17)*.88*z) for x,y in P]; col=(206,208,212); pen=lambda P,r,col=col:(d.line(p(P),fill=col,width=int(r*z),joint='curve'),[d.ellipse((x-r*z/2,y-r*z/2,x+r*z/2,y+r*z/2),fill=col) for x,y in p(P)])
            d.polygon(p([(44,31),(58,27),(76,26),(97,20),(92,26),(76,31),(60,32),(47,37)]),fill=o.under); pen([(31,2),(18,9),(13,14),(28,17),(27,22),(14,29),(2,33)],3.2); pen([(44,0),(37,28)],3.); pen([(33,12),(52,9)],2.4); pen([(51,14),(47,29)],2.8); pen([(50,18),(57,13),(61,14)],2.4); pen([(72,14),(64,16),(60,24),(63,28),(71,20),(73,13),(70,27),(74,27)],2.6); pen([(90,-1),(82,26)],3.); pen([(76,10),(99,6)],2.4); return
        ink=o.ink
        if o.logo=='fern': ft=ImageFont.truetype('C:/Windows/Fonts/BRUSHSCI.TTF',int(15*z)); d.text((cx-20*z,cy),'Fernandes',font=ft,fill=ink,anchor='mm'); return
        s=Image.open(ART+'fender.png').convert('L').crop((8,4,308,110)); W=int(48*z); H=int(W*s.height/s.width); s=s.resize((W,H),Image.LANCZOS); gold=(206,168,92) if not o.head else ink; x,y=int(cx-46.5*z),int(cy-H/2)
        if not o.head: im.paste(Image.new('RGB',s.size,ink),(x,y),s.filter(ImageFilter.MaxFilter(13))); im.paste(Image.new('RGB',s.size,gold),(x,y),s)
        else: im.paste(Image.new('RGB',s.size,ink),(x,y),s)
        ft=ImageFont.truetype(SANS,int(5.0*z)); d.text((cx+24*z,cy+2.2*z),o.label if hasattr(o,'label') else 'STRATOCASTER',font=ft,fill=ink,anchor='mm',stroke_width=int(.14*z))
    sheet.part(o.script.B,draw)
def boarded(o,s): # the fingerboard, its side, the nut and the neck's back
    maple=o.board=='m'; wood=getattr(o,'boardc',None) or tuple(int(v) for v in(getattr(o,'fing',o.neck) if maple else ROSE)); dot=(24,22,20) if maple else ((232,222,196) if not o.stick else (222,220,212)); S_=SADDLE-NUT; n_=list(range(3,o.frets+1,2)); n_=[n for n in n_ if n in(3,5,7,9,12,15,17,19,21,24)]+[12]+([24] if o.frets==24 else []); gap=(.30,.70) if o.lock or maple or True else ()
    def inlay(q,fr,w,h,im):
        if maple: # a finger's wear between the wires
            r=np.random.default_rng(4); a=np.asarray(im).astype('f4'); g=gaussian_filter(r.normal(0,1,(h,w)),(10,60)); g/=g.std(); a*=(1+.02*g)[...,None]; im.paste(Image.fromarray(a.clip(0,255).astype('u1')))
        for n in set(n_): x=(fr[n]+fr[n-1])/2; [q.ellipse((x-17,y*h-17*1.0,x+17,y*h+17*1.0),fill=dot) for y in(gap if n in(12,24) else (.5,))]
    if hasattr(o,'inlay'): inlay=o.inlay
    s.part(BOARD,board(S_,o.end-NUT,o.frets,inlay,wood=wood,edge=None,wire=(206,205,198) if not maple else (176,172,160))); b=o.neck
    def back(d,w,h,im):
        for y in range(h): v=y/h; d.line((0,y,w,y),fill=tuple(int(min(255,q*(.90+.10*np.sin(v*np.pi))+26*np.exp(-((v-.36)/.06)**2))) for q in b))
        if not o.stick: d.rectangle((0,h*.475,w*.93,h*.525),fill=tuple(int(v*.55) for v in b))
    s.part(BACK,back); s.flat(EDGE,tuple(int(v*.94) for v in wood)); s.flat(NUTB,(236,230,212))
def fittings(o,s,num=True):
    b=o.knob; dark=sum(b)<200; pen=(214,214,210) if dark else (150,120,70)
    def knob(q,w,h,im):
        m=w/2; q.rectangle((0,0,w,h),fill=b); [q.line((m+.97*m*np.sin(a),m-.97*m*np.cos(a),m+.86*m*np.sin(a),m-.86*m*np.cos(a)),fill=pen,width=9) for a in np.linspace(-2.5,2.5,11)]; e=tuple(int(v*.80) if not dark else v+40 for v in b); q.ellipse((.20*m,.20*m,1.80*m,1.80*m),fill=tuple(int(v*.97) if not dark else v+6 for v in b),outline=e,width=9); q.ellipse((.36*m,.36*m,1.64*m,1.64*m),outline=e,width=6); q.arc((.46*m,.46*m,1.54*m,1.54*m),195,290,fill=(255,255,255) if not dark else (96,96,104),width=10)
    s.part(KN,knob); s.part(KS,lambda q,w,h,im:[q.rectangle((0,0,w,h),fill=tuple(int(v*.9) for v in b))]+[q.line((x,0,x,h),fill=tuple(int(v*.72) if not dark else v+34 for v in b),width=6) for x in range(0,w,20)])
    s.metal(MET,o.metal if sum(o.metal)>250 else (66,66,71)); s.flat(DK,(19,19,21)); s.metal(PR,o.metal if sum(o.metal)>250 else (84,84,91)); s.flat(TIP,o.tip); s.metal(BRASS,tuple(int(v*.9) for v in o.metal)); m=c(*o.metal)*255
    def saddle(q,w,h,im):
        k=lambda f:tuple(int(min(255,v*f)) for v in m); q.rectangle((0,0,w,h),fill=k(.9)); q.rectangle((0,0,w,.10*h),fill=k(1.2)); [q.ellipse((x*w-95,.14*h,x*w+95,.30*h),fill=k(.25)) for x in(.24,.76)]; q.rectangle((.42*w,.06*h,.58*w,.42*h),fill=k(.2)); q.rectangle((0,.50*h,w,h),fill=k(.3)); [q.rectangle((.30*w,y*h,.70*w,(y+.034)*h),fill=k(1.)) for y in np.arange(.54,.92,.072)]; q.rectangle((.2*w,.93*h,.8*w,h),fill=k(.8))
    s.part(TP,saddle)
    def coils(q,w,h,im):
        q.rectangle((0,0,w,h),fill=(24,24,27)); q.rectangle((0,0,w,h),outline=(60,60,64),width=8); [(q.ellipse((x*w-15,y*h-15,x*w+15,y*h+15),fill=(120,118,114)),q.line((x*w-8,y*h,x*w+8,y*h),fill=(24,24,26),width=5)) for x in(.045,.955) for y in(.13,.5,.87)]; q.rounded_rectangle((.115*w,.09*h,.885*w,.91*h),16,fill=(4,4,5))
        for y in(.30,.70):
            q.rounded_rectangle((.1325*w,(y-.18)*h,.8675*w,(y+.18)*h),int(.18*h),fill=(20,20,22),outline=(56,56,60),width=7); [q.ellipse((w*(.5+(i/5-.5)*.585)-25,y*h-25,w*(.5+(i/5-.5)*.585)+25,y*h+25),fill=(168,167,162),outline=(6,6,7),width=6) for i in range(6)]
    def active(q,w,h,im):
        q.rectangle((0,0,w,h),fill=(19,19,21)); q.rectangle((0,0,w,h),outline=(54,54,58),width=8); [q.ellipse((x*w-14,y*h-14,x*w+14,y*h+14),fill=(64,64,68)) for x in(.045,.955) for y in(.12,.88)]; [q.ellipse((x*w-16,.5*h-16,x*w+16,.5*h+16),fill=(170,170,172)) for x in(.055,.945)]; q.rounded_rectangle((.115*w,.08*h,.885*w,.92*h),30,fill=(27,27,30),outline=(64,64,69),width=8); q.text((.80*w,.82*h),'EMG',font=ImageFont.truetype('C:/Windows/Fonts/ariblk.ttf',34),fill=(206,206,206),anchor='mm')
    s.part(PU,active if o.pu=='ee' else coils)
def paint(what='sc_black',size=512):
    o=setup(what); f=front(o); b=rear(o); h,hb=heads(o); s=Sheet(); s.put(f,o.FR,FRONT); s.put(b,o.BK,REAR); s.put(h,o.HF,FACE1); s.put(hb,o.HB,FACE2); lettering(o,s); boarded(o,s); fittings(o,s)
    side=o.side or (o.edge if o.kind=='burst' else o.coat); s.flat(SIDE,tuple(int(v*.97) for v in side)); s.flat(EXTRA,tuple(int(v*.95) for v in(o.neck if not (o.shape=='morello') else (200,152,90)))); return s.out(size)
if __name__=='__main__':
    for k in('sc_black','homeless','hm_pink'): m=model(k); print(k,m.count,'triangles',len(m.f),'uv',m.v['uv'].min(0),m.v['uv'].max(0))
