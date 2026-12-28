# O AMATCH, o apresentador: desenhado por contas, com boca, olhos, braços e respiração.
import math, skia
P=skia.Paint
def col(h,a=255): return skia.Color((h>>16)&255,(h>>8)&255,h&255,a)
INK=0x1B2140;SKIN=0xF2B48C;SKIN2=0xE39A74;HAIR=0x24408F;HAIR2=0x35C8F0;HOOD=0x2C3358;HOOD2=0xFF7A4D;TEE=0xFFF3E2;CREAM=0xFFF3E2;GOLD=0xFFD23F
def fill(c,a=255): return P(AntiAlias=True,Color=col(c,a))
def line(c,w): return P(AntiAlias=True,Color=col(c),Style=P.kStroke_Style,StrokeWidth=w,StrokeCap=P.kRound_Cap,StrokeJoin=P.kRound_Join)
def path(*c):
    p=skia.Path()
    for q in c:
        k=q[0]; {'M':p.moveTo,'L':p.lineTo,'Q':p.quadTo,'C':p.cubicTo,'Z':lambda:p.close()}[k](*q[1:])
    return p
def both(c,p,f,w=9,ink=INK): c.drawPath(p,fill(f)); c.drawPath(p,line(ink,w))
# bocas: abertura, largura, redondeza
MOUTH={'X':(0,1.0,0),'A':(1.0,1.0,.1),'E':(.5,1.15,0),'I':(.28,1.25,0),'O':(.75,.62,1),'U':(.38,.42,1),'M':(0,.8,0),'F':(.14,.9,0)}
def arm(c,sx,sy,hx,hy,side,kind):
    """braço do ombro (sx,sy) à mão (hx,hy), com o cotovelo para fora"""
    L=165.; dx,dy=hx-sx,hy-sy; d=min(math.hypot(dx,dy),2*L-2); a=math.atan2(dy,dx); b=math.acos(max(-1,min(1,d/(2*L))))
    ex,ey=sx+L*math.cos(a+side*b),sy+L*math.sin(a+side*b); hx,hy=sx+d*math.cos(a),sy+d*math.sin(a)
    wx,wy=ex+(hx-ex)*.80,ey+(hy-ey)*.80
    sl=path(('M',sx,sy),('Q',ex,ey,wx,wy))
    sl=skia.Path(); sl.moveTo(sx,sy); sl.cubicTo(sx+(ex-sx)*.75,sy+(ey-sy)*.75,ex+(wx-ex)*.2,ey+(wy-ey)*.2,wx,wy)
    c.drawPath(line(INK,1) and sl,line(INK,92)); c.drawPath(sl,line(HOOD,74))
    t=math.degrees(math.atan2(hy-ey,hx-ex))
    c.save(); c.translate(hx,hy); c.rotate(t)
    # punho
    c.drawRoundRect(skia.Rect.MakeXYWH(-52,-43,30,86),14,14,fill(HOOD2)); c.drawRoundRect(skia.Rect.MakeXYWH(-52,-43,30,86),14,14,line(INK,9))
    s=-side
    if kind=='point':
        f=skia.Path(); f.moveTo(14,-14*s); f.lineTo(82,-16*s); c.drawPath(f,line(INK,40)); 
        o=skia.Path(); o.addOval(skia.Rect.MakeXYWH(-26,-34,68,68)); both(c,o,SKIN)
        c.drawPath(f,line(SKIN,23)); 
        k=skia.Path(); k.moveTo(6,8*s); k.quadTo(26,2*s,34,14*s); c.drawPath(k,line(INK,7))
    elif kind=='pen':
        p=skia.Path(); p.moveTo(10,46*s); p.lineTo(62,-92*s); c.drawPath(p,line(INK,34)); c.drawPath(p,line(GOLD,18))
        q=skia.Path(); q.moveTo(62,-92*s); q.lineTo(70,-113*s); c.drawPath(q,line(INK,18))
        o=skia.Path(); o.addOval(skia.Rect.MakeXYWH(-26,-34,72,68)); both(c,o,SKIN)
        for i in (-10,8): 
            k=skia.Path(); k.moveTo(22,i); k.lineTo(42,i-2); c.drawPath(k,line(INK,6))
    elif kind=='thumb':
        f=skia.Path(); f.moveTo(6,20*s); f.lineTo(14,66*s); c.drawPath(f,line(INK,40))
        o=skia.Path(); o.addOval(skia.Rect.MakeXYWH(-26,-34,72,68)); both(c,o,SKIN); c.drawPath(f,line(SKIN,23))
        for i in (-6,10):
            k=skia.Path(); k.moveTo(20,i); k.lineTo(42,i); c.drawPath(k,line(INK,6))
    else:  # mão aberta
        fs=[(-46,40),(-20,62),(6,68),(30,58)]
        g=skia.Path()
        for an,l in fs: g.moveTo(10,0); g.lineTo(10+l*math.cos(math.radians(an))*1.05,l*math.sin(math.radians(an))*1.05)
        g.moveTo(-4,-18*s*-1); g.lineTo(14,52*s if abs(s) else 0)
        c.drawPath(g,line(INK,38)); o=skia.Path(); o.addOval(skia.Rect.MakeXYWH(-28,-36,68,72)); both(c,o,SKIN); c.drawPath(g,line(SKIN,21))
    c.restore()
def draw(c,t,mouth='X',blink=0.,look=(0,0),brow=0.,smile=1.,nod=0.,tilt=0.,left=('rest',),right=('rest',),energy=0.):
    """Pé da figura em (0,0), a cabeça para cima; cerca de 900 de altura e 620 de largura. left/right: (gesto, x, y) da mão."""
    br=math.sin(t*2.1)*5
    # corpo
    top=-372+br*.6
    H=(0,-560+br+nod)
    # cabelo de trás
    c.save(); c.translate(*H); c.rotate(tilt)
    sw=math.sin(t*2.1-.7)*5-tilt*.8
    b=path(('M',-190,-60),('C',-206,40,-186,96,-150,120),('L',150,120),('C',186,96,206,40,190,-60),('Z',))
    both(c,b,HAIR); c.restore()
    body=path(('M',-86,top),('C',-214,top+6,-240,top+80,-236,0),('L',236,0),('C',240,top+80,214,top+6,86,top),('Z',))
    # pescoço
    n=skia.Path(); n.moveTo(0,-430); n.lineTo(0,top+30); 
    both(c,body,HOOD)
    c.drawPath(n,line(INK,112)); c.drawPath(n,line(SKIN2,94))
    # camiseta, com o rebento
    te=path(('M',-74,top+10),('C',-50,top+70,50,top+70,74,top+10),('L',112,0),('L',-112,0),('Z',)); both(c,te,TEE)
    e=skia.Path(); e.moveTo(0,-108); e.lineTo(0,-150); c.drawPath(e,line(INK,9))
    for s in (-1,1):
        l=path(('M',0,-150),('C',s*12,-190,s*60,-194,s*68,-178),('C',s*58,-150,s*26,-138,0,-150),('Z',)); both(c,l,GOLD,8)
    # gola alta do casaco, aberta
    for s in (-1,1):
        g=path(('M',s*70,top-44),('C',s*128,top-40,s*140,top+20,s*136,top+60),('L',s*112,top+150),('C',s*96,top+80,s*62,top+30,s*70,top-44),('Z',)); both(c,g,HOOD2)
    # auscultadores ao pescoço
    ph=path(('M',-124,top+58),('C',-150,top-34,-90,top-66,-70,top-40)); 
    for s in (-1,1):
        o=skia.Path(); o.addRoundRect(skia.Rect.MakeXYWH(s*122-27,top+32,54,84),22,22); both(c,o,GOLD); q=skia.Path(); q.moveTo(s*122,top+56); q.lineTo(s*122,top+92); c.drawPath(q,line(INK,8))
    # cabeça
    c.save(); c.translate(*H); c.rotate(tilt)
    for s in (-1,1):
        o=skia.Path(); o.addOval(skia.Rect.MakeXYWH(s*176-30,-6,60,74)); both(c,o,SKIN)
    op,wd,rd=MOUTH[mouth]
    jaw=op*16
    f=path(('M',-176,-30),('C',-180,-200,180,-200,176,-30),('C',178,60,150,112+jaw*.6,64,158+jaw),('Q',0,182+jaw,-64,158+jaw),('C',-150,112+jaw*.6,-178,60,-176,-30),('Z',)); both(c,f,SKIN)
    lx,ly=look
    fx,fy=lx*9,ly*7
    for s in (-1,1): c.drawOval(skia.Rect.MakeXYWH(s*112-28+fx,52+fy,56,30),fill(0xFF7A6B,60))
    # olhos
    for s in (-1,1):
        ex,ey=s*70+fx,6+fy; k=max(.06,1-blink)
        if blink>.8:
            q=skia.Path(); q.moveTo(ex-32,ey+4); q.quadTo(ex,ey+24 if smile<1.2 else ey-22,ex+32,ey+4); c.drawPath(q,line(INK,10))
        else:
            R=skia.Rect.MakeXYWH(ex-34,ey-34*k,68,70*k); c.drawOval(R,fill(0xFFFFFF)); c.save(); p=skia.Path(); p.addOval(R); c.clipPath(p,True)
            c.drawOval(skia.Rect.MakeXYWH(ex-24+lx*9,ey-32+ly*8,48,66),fill(0xF2A01E)); c.drawOval(skia.Rect.MakeXYWH(ex-15+lx*10,ey-20+ly*8,30,42),fill(INK)); c.drawCircle(ex+9+lx*8,ey-15+ly*8,9,fill(0xFFFFFF)); c.drawCircle(ex-9+lx*8,ey+17+ly*8,5,fill(0xFFFFFF,200)); c.restore()
            q=skia.Path(); q.moveTo(ex-s*38,ey-20*k); q.cubicTo(ex-s*20,ey-44*k,ex+s*24,ey-46*k,ex+s*42,ey-26*k); c.drawPath(q,line(INK,13))
        by=ey-58-brow*13-(7 if s>0 else 0)
        q=skia.Path(); q.moveTo(ex-s*34,by+8-brow*4); q.quadTo(ex+s*8,by-12,ex+s*40,by+2); c.drawPath(q,line(HAIR,17))
    q=skia.Path(); q.moveTo(-6+fx*1.4,44+fy); q.quadTo(4+fx*1.4,52+fy,10+fx*1.4,43+fy); c.drawPath(q,line(SKIN2,8))
    # boca
    mx,my=fx*1.2,100+fy
    if op<=.02:
        w=34*wd; q=skia.Path(); q.moveTo(mx-w*.8,my+3); q.quadTo(mx+w*.3,my+18*smile,mx+w*1.15,my-10*smile); c.drawPath(q,line(INK,9))
    else:
        w=36*wd; hh=46*op+8
        if rd>.5: m=skia.Path(); m.addOval(skia.Rect.MakeXYWH(mx-w*.95,my-hh*.45,w*1.9,hh*1.15))
        else: m=path(('M',mx-w,my-5),('Q',mx,my+3,mx+w,my-5),('C',mx+w*.92,my+hh*1.05,mx-w*.92,my+hh*1.05,mx-w,my-5),('Z',))
        c.drawPath(m,fill(0x7A1F35)); c.save(); c.clipPath(m,True)
        c.drawOval(skia.Rect.MakeXYWH(mx-w*.7,my+hh*.42,w*1.4,hh*.8),fill(0xFF6F7D))
        if rd<.5: c.drawRect(skia.Rect.MakeXYWH(mx-w,my-10,w*2,14+4*op),fill(0xFFFFFF))
        c.restore(); c.drawPath(m,line(INK,8))
    # franja
    w=math.sin(t*2.1-.7)*3-tilt*.7
    pts=[(-190,30),(-232+w,-34),(-196,-66),(-262+w,-128),(-190,-142),(-236+w,-226),(-140,-208),(-138+w*1.6,-304),(-60,-236),(-6+w*1.8,-338),(42,-242),(120+w*1.6,-314),(128,-214),(222+w,-236),(184,-146),(256+w,-132),(196,-68),(230+w,-34),(190,30),(170,-34),(150,-78),(112,-22),(74,-92),(20,-26),(-22,-98),(-66,-34),(-104,-96),(-142,-36),(-168,-44)]
    g=skia.Path(); g.moveTo(*pts[0])
    for i in range(1,len(pts)):
        (x0,y0),(x1,y1)=pts[i-1],pts[i]; k=.13 if i<19 else .08; g.quadTo((x0+x1)/2+(y1-y0)*k*(1 if i%2 else -1),(y0+y1)/2-(x1-x0)*k*(1 if i%2 else -1),x1,y1)
    g.close(); both(c,g,HAIR)
    for a0 in ((-150,-150,-118+w,-236),(-40,-160,-10+w,-272),(74,-160,104+w,-254),(150,-122,196+w,-196)):
        q=skia.Path(); q.moveTo(a0[0],a0[1]); q.quadTo((a0[0]+a0[2])/2-10,(a0[1]+a0[3])/2,a0[2],a0[3]); c.drawPath(q,line(HAIR2,13))
    c.restore()
    for (g,*xy),s in ((left,-1),(right,1)):
        sx,sy=s*186,top+92
        if g=='rest': x,y=s*(272+3*math.sin(t*2.1)),-40+br
        else: x,y=xy
        arm(c,sx,sy,x,y,s if g!='rest' else -s,{'rest':'open'}.get(g,g))
if __name__=='__main__':
    s=skia.Surface(1900,1000); c=s.getCanvas(); c.clear(col(0x3D55B8))
    c.save(); c.translate(330,985); draw(c,0,'A',0,(.3,0),1,left=('open',-300,-420),right=('pen',290,-330)); c.restore()
    c.save(); c.translate(960,985); draw(c,1,'X',0,(0,0),0); c.restore()
    c.save(); c.translate(1570,985); draw(c,2,'O',0,(-1,0),.5,tilt=5,left=('point',-320,-330),right=('thumb',270,-260)); c.restore()
    s.makeImageSnapshot().save('amatch.png')
