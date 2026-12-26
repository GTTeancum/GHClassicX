"""The teardrops on his highway: read by packit.py"""
def drop(x,y,s,a,cols):
    # a round body whose tail curls over: a spine that bends, thinner all the way
    for grow,col in zip((1,.62,.30),cols):
        A,B=[],[]
        for t in np.linspace(0,1,26):
            th=2.5*t**1.15; X=.55*(1-math.cos(th)); Y=-.35+.95*math.sin(th)/1.0*.95 if 0 else -.35+1.05*math.sin(th*.8); w=(.60*(1-t)**.75*min(1,(t*9+.05)**.5))*grow
            dx,dy=.55*math.sin(th),.84*math.cos(th*.8); l=math.hypot(dx,dy)+1e-6; A.append((X-dy/l*w,Y+dx/l*w)); B.append((X+dy/l*w,Y-dx/l*w))
            if grow<1 and t>.62: break
        q=A+B[::-1]; d.polygon([(x+s*(X*math.cos(a)-Y*math.sin(a)),y+s*(X*math.sin(a)+Y*math.cos(a))) for X,Y in q],fill=col)
        X,Y=0,-.35; r_=.60*grow; cx_,cy_=x+s*(X*math.cos(a)-Y*math.sin(a)),y+s*(X*math.sin(a)+Y*math.cos(a)); d.ellipse([cx_-s*r_,cy_-s*r_,cx_+s*r_,cy_+s*r_],fill=col)
# end
for _ in range(9000): break
