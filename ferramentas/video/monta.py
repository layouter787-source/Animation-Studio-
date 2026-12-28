# Monta um vídeo: python monta.py <guião> [v]   (v = ao alto)
import sys,math,wave,subprocess,numpy as np,skia,soundfile as sf
sys.path.insert(0,'.')
from guioes import V; import amatch; from amatch import col,fill,line,INK,GOLD
N=sys.argv[1]; UP=len(sys.argv)>2 and sys.argv[2]=='v'; W,H=(1080,1920) if UP else (1920,1080); R=30; SR=48000
OUT=f'{N}{"-ao-alto" if UP else ""}'
TF=lambda w:skia.Typeface.MakeFromFile(f'/usr/share/fonts/opentype/inter/InterDisplay-{w}.otf')
XB,BD=TF('ExtraBold'),TF('SemiBold')
ease=lambda u:1-(1-max(0,min(1,u)))**4
def back(u): u=max(0,min(1,u)); return 1+2.7*(u-1)**3+1.7*(u-1)**2
def sm(u): u=max(0,min(1,u)); return u*u*(3-2*u)
# ---------- vozes e tempos
MAP={}
for k,v in {'A':'aɐ','E':'eɛəæ','I':'iɪjystdnlɾzʃʒkgɡɲʎxhrɹŋ','O':'oɔ','U':'uʊw','M':'mbp','F':'fv'}.items():
    for ch in v: MAP[ch]=k
sc=[];T=0
for i,(say,see,title,pose,bg) in enumerate(V[N]):
    a,r=sf.read(f'falas/{N}-{i}.wav'); m=int(len(a)*SR/r); a=np.interp(np.arange(m)*r/SR,np.arange(len(a)),a)
    lead=.12 if i else .05; tail=.24 if i<len(V[N])-1 else 1.6
    n=int(round((lead+m/SR+tail)*R)); hop=SR//R
    e=np.array([np.sqrt(np.mean(a[j*hop:(j+1)*hop]**2)+1e-12) for j in range(-(-m//hop))]); e/=np.percentile(e,95)
    ph=[MAP[ch] for ch in open(f'falas/{N}-{i}.txt').read() if ch in MAP]; w=np.array([1.7 if p in 'AEOU' else .8 for p in ph]); cw=np.cumsum(w)/w.sum()
    act=np.cumsum(np.where(e>.12,1.,.0)); act/=act[-1]; f0=int(lead*R); mouth=['X']*n; en=[0.]*n
    for j in range(len(e)):
        if f0+j<n:
            p=ph[min(len(ph)-1,int(np.searchsorted(cw,act[j]-1e-9)))]; mouth[f0+j]=('X' if e[j]<.10 else 'E' if p=='A' and e[j]<.45 else p); en[f0+j]=min(1,e[j])
    for j in range(1,n,2): mouth[j]=mouth[j-1] if mouth[j]!='M' else 'M'
    # legendas: pedaços curtos, no tempo da fala
    ws=say.split(' ');ch=[];cur=[]
    for q in ws:
        cur.append(q)
        if len(' '.join(cur))>(20 if UP else 30) or q[-1] in '.!?:,' and len(' '.join(cur))>9: ch.append(' '.join(cur));cur=[]
    if cur: 
        if ch and len(' '.join(cur))<8: ch[-1]+=' '+' '.join(cur)
        else: ch.append(' '.join(cur))
    L=np.cumsum([len(q)+(5 if q[-1] in '.!?' else 2) for q in ch]); L=L/L[-1]; cap=[]
    for j in range(n):
        u=act[min(len(act)-1,max(0,j-f0))]; cap.append(int(min(len(ch)-1,np.searchsorted(L,u-1e-9))))
    sc.append(dict(a=a,t0=T/R,lead=lead,n=n,see=see,title=title,pose=pose,bg=bg,mouth=mouth,en=en,cap=cap,ch=ch)); T+=n
# ---------- som
def sound():
    n=int(T/R*SR); v=np.zeros(n+SR*2)
    for s in sc: i=int((s['t0']+s['lead'])*SR); v[i:i+len(s['a'])]+=s['a']
    v*=.80/np.abs(v).max(); x=np.zeros(n+SR*2); rng=np.random.default_rng(4); hz=lambda m:440*2**((m-69)/12)
    def add(z,t,q,g):
        i=int(t*SR)
        if i<n: z[i:i+len(q)]+=g*q[:len(z)-i]
    def pluck(fq,d=.8):
        k=int(SR/fq);b=np.convolve(rng.uniform(-1,1,k),[.25,.5,.25],'same');o=np.empty(int(d*SR))
        for i in range(0,len(o),k): m=min(k,len(o)-i);o[i:i+m]=b[:m];b=.996*(b*.5+np.roll(b,1)*.5)
        return o*np.minimum(1,np.arange(len(o))/60)*np.exp(-np.arange(len(o))/SR*3)
    def tone(f,d,k): t=np.arange(int(d*SR))/SR;return np.sin(2*np.pi*f*t)*np.exp(-t*k)*np.minimum(1,t*300)
    t=np.arange(int(.22*SR))/SR;kick=np.sin(2*np.pi*(48*t+9*(1-np.exp(-t*32))))*np.exp(-t*15)
    ch=[(60,64,67,72),(57,60,64,69),(53,57,60,65),(55,59,62,67)];B=60/108;P={}
    for b in range(int(T/R/B)+1):
        c=ch[(b//4)%4]
        for h,k in ((0,b%4),(.5,(b+2)%4)):
            m=c[k]+(12 if (b+int(h*2))%3==0 else 0)
            if m not in P: P[m]=pluck(hz(m))
            add(x,(b+h)*B,P[m],.5)
        if b%2==0: add(x,b*B,tone(hz(c[0]-24),.8,3),.36)
        add(x,b*B,kick,.4)
    env=np.convolve(np.abs(v),np.ones(4800)/4800,'same'); x*=.26*(1-.62*np.clip(env/.06,0,1))
    for s in sc[1:]:
        q=np.arange(int(.14*SR))/SR; add(x,s['t0']+.02,np.sin(2*np.pi*(360*q+1500*q*q))*np.exp(-q*28),.10)
    o=(v+x)[:n]; f=int(.8*SR); o[-f:]*=np.linspace(1,0,f); o=np.tanh(o*1.15); o*=.89/np.abs(o).max()
    w=wave.open(OUT+'.wav','wb');w.setnchannels(1);w.setsampwidth(2);w.setframerate(SR);w.writeframes((o*32767).astype('<i2').tobytes());w.close()
sound()
# ---------- imagem
def load(n,w,h,box):
    p=subprocess.run(['ffmpeg','-loglevel','error','-i',f'raw/{n}.mp4','-vf',f'crop={box[2]}:{box[3]}:{box[0]}:{box[1]},scale={w}:{h}:flags=lanczos','-f','rawvideo','-pix_fmt','rgba','-'],capture_output=True).stdout
    return np.frombuffer(p,np.uint8).reshape(-1,h,w,4)
def still(p):
    q=subprocess.run(['ffmpeg','-loglevel','error','-i',p,'-vf','scale=2560:1440:flags=lanczos','-f','rawvideo','-pix_fmt','rgba','-'],capture_output=True).stdout
    return skia.Image.fromarray(np.frombuffer(q,np.uint8).reshape(1440,2560,4).copy(),colorType=skia.kRGBA_8888_ColorType)
sees={q[1] for q in V[N]}
film=[still(f'raw/filme{i}.ppm') for i in range(12)] if sees&{'filme','pulo'} else []
voo=[still(f'raw/unicas{i}.ppm') for i in range(24)] if 'voo' in sees else []
icon=skia.Image.open('icon.img'); SO=skia.SamplingOptions(skia.CubicResampler.Mitchell())
RR=skia.Rect.MakeXYWH
def rich(c,s,cx,y,size,f,align='c',maxw=1e9,shade=False):
    """título palavra a palavra; *assim* na cor de destaque. Devolve a altura."""
    hot=False; ws=[]
    for q in s.split(' '):
        h=hot or q.startswith('*'); hot=h and not q.endswith('*'); ws.append((q.strip('*'),h))
    ft=skia.Font(XB,size); sp=ft.measureText(' '); lines=[[]]; x=0
    for q,h in ws:
        w=ft.measureText(q)
        if x and x+w>maxw: lines.append([]);x=0
        lines[-1].append((q,h,w)); x+=w+sp
    k=0
    for l in lines:
        t=sum(w for *_,w in l)+sp*(len(l)-1); x=cx-t/2 if align=='c' else cx
        for q,h,w in l:
            u=back((f-2-k*2.2)/10)
            if f-2-k*2.2>0:
                c.save(); c.translate(x+w/2,y-size*.35); c.scale(max(.01,u),max(.01,u)); c.translate(-x-w/2,-y+size*.35)
                if shade: c.drawString(q,x,y,ft,line(INK,size*.2))
                c.drawString(q,x,y,ft,fill(GOLD if h else 0xFFFFFF)); c.restore()
            x+=w+sp;k+=1
        y+=size*1.08
    return len(lines)*size*1.08
def caption(c,s,j):
    q=s['ch'][s['cap'][j]]; size=54 if UP else 42; ft=skia.Font(BD,size); w=ft.measureText(q); k=s['see'] if isinstance(s['see'],str) else 'clip'; cx=W/2 if UP else {'clip':696,'filme':1240,'voo':960}.get(k,560); y={'amatch':820,'pulo':1062,'filme':1390,'fim':1035,'clip':1165,'voo':1165}[k] if UP else 1030
    if w>W-110: size*=(W-110)/w; ft=skia.Font(BD,size); w=ft.measureText(q)
    c.drawRoundRect(RR(cx-w/2-28,y-size*1.02,w+56,size*1.5),size*.42,size*.42,fill(INK,235)); c.drawString(q,cx-w/2,y,ft,fill(0xFFFFFF))
def ground(c,s,f,prev,fx,fy):
    def one(h):
        c.drawRect(RR(0,0,W,H),fill(h)); lum=lambda h,k:(min(255,int((h>>16&255)*k+14))<<16)|(min(255,int((h>>8&255)*k+14))<<8)|min(255,int((h&255)*k+14))
        for i in range(3): c.drawCircle(fx,H*1.02,max(W,H)*(.66-.17*i),fill(lum(h,1.04+.07*i)))
    if prev and f<12:
        one(prev); c.save(); p=skia.Path(); p.addCircle(fx,fy,ease(f/12)*math.hypot(W,H)*1.05+2); c.clipPath(p,True); one(s['bg'] or 0x3D55B8); c.restore()
    else: one(s['bg'] or 0x3D55B8)
gf=0
def him(c,s,j,x,y,k,f,enter=False):
    t=gf/R; e=s['en'][j]; b=(t*.31)%1; bl=1 if (t%3.4)<.12 else 0; pose=s['pose'] or 'show'; g=ease((j-3)/12); late=j>s['n']*.6
    sw=math.sin(t*3.1)*10; rest=lambda sd:(sd*272,-40)
    def to(sd,tx,ty): a=rest(sd); return a[0]+(tx-a[0])*g,a[1]+(ty-a[1])*g
    L=('rest',);Q=('rest',); tilt=math.sin(t*1.3)*1.8; look=(0,0); brow=.25+e*.5
    if pose=='wave': Q=('open',*to(1,300+34*math.sin(t*11)*(1 if j<45 else .2),-470)); 
    elif pose=='think': Q=('point',*to(1,262,-440+sw)); tilt+=4; brow=1; look=(.5,-.7) if j<30 else (0,0)
    elif pose=='show': L=('open',*to(-1,-330,-330+sw)); Q=('open',*to(1,320,-300-sw)); 
    elif pose=='point': L=('point',*to(-1,-318,-390+sw)); look=(-.9,-.15) if (j//40)%2==0 else (0,0); Q=('open',*to(1,270,-210-sw)) if late else ('rest',)
    elif pose=='thumb': Q=('thumb',*to(1,285,-350+sw)); look=(0,0)
    elif pose=='pen': Q=('pen',*to(1,290,-350+sw)); L=('open',*to(-1,-300,-260-sw)) if late else ('rest',)
    c.save(); c.translate(x,y+(1-(back(f/13) if enter else 1))*420); c.scale(k,k)
    amatch.draw(c,t,s['mouth'][j],bl,look,brow,1.,nod=-e*7,tilt=tilt,left=L,right=Q); c.restore()
def card(c,im,x,y,w,h,f,r=34):
    u=back(f/12); c.save(); c.translate(x+w/2,y+h/2+(1-u)*80); z=.9+.1*u; c.scale(z,z); c.translate(-w/2,-h/2)
    c.drawRoundRect(RR(-12+8,-12+16,w+24,h+24),r+10,r+10,fill(INK,90)); c.drawRoundRect(RR(-12,-12,w+24,h+24),r+10,r+10,fill(INK))
    p=skia.Path(); p.addRoundRect(RR(0,0,w,h),r,r); c.clipPath(p,True); c.drawImageRect(im,RR(0,0,w,h),SO); c.restore()
def fshot(f): return film[int(f*12/R)%12]
sur=skia.Surface(W,H); buf=np.zeros((H,W,4),np.uint8)
ff=subprocess.Popen(['ffmpeg','-loglevel','error','-y','-f','rawvideo','-pix_fmt','rgba','-s',f'{W}x{H}','-r',str(R),'-i','-','-i',OUT+'.wav','-c:v','libx264','-preset','veryfast','-crf','18','-pix_fmt','yuv420p','-c:a','aac','-b:a','192k','-movflags','+faststart','-shortest',OUT+'.mp4'],stdin=subprocess.PIPE)
prev=0;cache=(None,None);was=None
for i,s in enumerate(sc):
    see=s['see']; clip=isinstance(see,tuple)
    if clip:
        cw,chh=(1040,585) if UP else (1296,729); box=(0,0,1920,1080)
        if cache[0]!=see[0]: cache=(see[0],load(see[0],cw,chh,box))
        fr=cache[1]
    kind='clip' if clip else see
    for f in range(s['n']):
        c=sur.getCanvas(); fresh=was!=kind; bigx=(W/2 if UP else 1440)
        px,py,pk=(W/2,1960,1.0) if UP else ((1640,1100,.80) if clip else (1400,1110,1.06))
        ground(c,s,f,prev,px,py-500*pk)
        if clip:
            a,b=see[1]*(len(fr)-1),see[2]*(len(fr)-1); im=skia.Image.fromarray(fr[int(a+(b-a)*min(1,f/max(1,s['n']-14)))].copy(),colorType=skia.kRGBA_8888_ColorType)
            if UP: rich(c,s['title'],W/2,350 if skia.Font(XB,88).measureText(s['title'].replace('*',''))<960 else 285,88,f,maxw=960); him(c,s,f,px,py+60,.92,f,fresh); card(c,im,20,490,cw,chh,f)
            else: him(c,s,f,px,py,pk,f,fresh); card(c,im,48,190,cw,chh,f); rich(c,s['title'],696,132,84,f)
        elif see=='amatch':
            if UP: rich(c,s['title'],W/2,390,118,f,maxw=960); him(c,s,f,W/2,1990,1.22,f,fresh)
            else: rich(c,s['title'],110,430,138,f,'l',maxw=880); him(c,s,f,1390,1130,1.12,f,fresh)
        elif see=='voo':
            im=voo[int(f*12/R)%24]
            if UP: rich(c,s['title'],W/2,330,96,f,maxw=960); him(c,s,f,px,py+60,.92,f,fresh); card(c,im,20,490,1040,585,f)
            else: c.drawImageRect(im,RR(0,0,W,H),SO); rich(c,s['title'],960,935,104,f,shade=True)
        elif see=='pulo':
            cx,cy,r=(W/2,640,330) if UP else (560,560,370); u=back(f/13); him(c,s,f,*((W/2,1990,1.0) if UP else (1390,1130,1.12)),f,fresh)
            c.save(); c.translate(cx,cy); c.scale(max(.01,u),max(.01,u)); c.drawCircle(8,16,r+14,fill(INK,90)); c.drawCircle(0,0,r+14,fill(INK)); p=skia.Path(); p.addCircle(0,0,r); c.clipPath(p,True)
            q=fshot(f); z=2*r/1240; c.drawImageRect(q,RR(-1280*z,-830*z,2560*z,1440*z),SO); c.restore()
            rich(c,s['title'],cx,(250 if UP else 142),104 if UP else 92,f)
        elif see=='filme':
            if UP: card(c,(lambda q:q)(fshot(f).makeSubset(skia.IRect.MakeXYWH(560,0,1440,1440))),40,440,1000,1000*.72 if False else 1000,f); rich(c,s['title'],W/2,350,104,f,maxw=980); s['pose']='show'; him(c,s,f,W/2,2150,.80,f,fresh)
            else: z=1+.05*f/s['n']; c.drawImageRect(fshot(f),RR(-(z-1)*960,-(z-1)*900,1920*z,1080*z),SO); s['pose']='point' if f<0 else 'show'; him(c,s,f,330,1110,.66,f,True); rich(c,s['title'],1240,935,104,f,shade=True)
        else:
            u=back(f/12); z=(300 if UP else 270)*max(.01,u); cx,cy=(W/2,430) if UP else (560,290); him(c,s,f,*((W/2,1990,1.05) if UP else (1420,1130,1.12)),f,fresh)
            p=skia.Path(); p.addRoundRect(RR(cx-z/2,cy-z/2,z,z),z*.23,z*.23); c.save(); c.clipPath(p,True); c.drawImageRect(icon,RR(cx-z/2,cy-z/2,z,z),SO); c.restore()
            rich(c,'Animation Studio',cx,cy+(290 if UP else 270),112,f-6); rich(c,'Desenha. Anima. *Compartilha.*',cx,cy+(385 if UP else 360),58,f-14)
            u=back((f-34)/12)
            if f>34: 
                yy=cy+(490 if UP else 470); c.save(); c.translate(cx,yy); k=u*(1+.03*math.sin(f*.25)); c.scale(k,k); c.drawRoundRect(RR(-190,-50,380,100),50,50,fill(0xF0324B)); ft=skia.Font(XB,50); w=ft.measureText('Inscreva-se'); c.drawString('Inscreva-se',-w/2,18,ft,fill(0xFFFFFF)); c.restore()
                for k,(dx,h) in enumerate(((-262,0x3D7BF0),(262,0x22B07D))):  # curtir e comentar, logo a seguir
                    u=back((f-42-k*8)/12)
                    if f-42-k*8<=0: continue
                    c.save(); c.translate(cx+dx,yy); z=u*(1+.05*math.sin(f*.25+1+k)); c.scale(z,z); c.drawCircle(0,0,52,fill(h)); q=skia.Path(); wh=fill(0xFFFFFF)
                    if k==0:  # polegar
                        c.drawRoundRect(RR(-29,-6,13,32),4,4,wh); q.moveTo(-11,-5); q.lineTo(1,-30); q.cubicTo(12,-30,14,-20,11,-9); q.lineTo(24,-9); q.cubicTo(32,-9,32,-1,30,5); q.lineTo(25,20); q.cubicTo(23,26,18,26,14,26); q.lineTo(-2,26); q.lineTo(-11,22); q.close(); c.drawPath(q,wh)
                    else:  # balão
                        c.drawRoundRect(RR(-29,-26,58,42),14,14,wh); q.moveTo(-15,10); q.lineTo(-15,30); q.lineTo(5,12); q.close(); c.drawPath(q,wh)
                        for x in (-14,0,14): c.drawCircle(x,-5,4,fill(h))
                    c.restore()
        caption(c,s,f)
        sur.readPixels(skia.ImageInfo.Make(W,H,skia.kRGBA_8888_ColorType,skia.kPremul_AlphaType),buf); ff.stdin.write(buf.tobytes()); gf+=1
    prev=s['bg'] or 0x3D55B8; was=kind
ff.stdin.close(); ff.wait(); print(OUT,round(T/R,1),'s')
