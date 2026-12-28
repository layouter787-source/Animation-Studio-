# Capas dos vídeos (1280x720), com o ecrã verdadeiro do app: python capa.py <nome>  -> capa-<nome>.png
import sys,math,subprocess,numpy as np,skia
sys.path.insert(0,'.'); import amatch
from amatch import fill,line,INK,GOLD
S=2; W,H=1280*S,720*S
XB=skia.Typeface.MakeFromFile('/usr/share/fonts/opentype/inter/InterDisplay-Black.otf') or skia.Typeface.MakeFromFile('/usr/share/fonts/opentype/inter/InterDisplay-ExtraBold.otf')
# o bichinho, recortado do fundo: um frame em que está no ar
def recorta(p):
    a=np.frombuffer(open(p,'rb').read()[-W*H*0-3840*2160*3:],np.uint8).reshape(2160,3840,3).astype(int)
    from scipy import ndimage as nd
    bg=a[900,2600]; d=np.abs(a-bg).max(2); m=d>26; m[1800:]=False
    L,n=nd.label(nd.binary_closing(m,iterations=2)); k=L[1000:1500,1920][L[1000:1500,1920]>0]; k=np.bincount(k).argmax(); m=nd.binary_fill_holes(L==k)
    y,x=np.nonzero(m); b=(y.min()-6,y.max()+7,x.min()-6,x.max()+7); al=np.clip(nd.gaussian_filter(nd.binary_erosion(m,iterations=1).astype(float),1.1),0,1)
    o=np.dstack([a,al*255]).astype(np.uint8)[b[0]:b[1],b[2]:b[3]]; print(p,o.shape,b); return o
# nome: (título, gravação, momento 0..1, fundo claro/médio/escuro, pose da mão)
CAPAS={'caixa':('MÃO TREMENDO?','f4forma',.72,(0xFF16A88C,0xFF0B5E66,0xFF062A3A)),
 'titulos':('PÕE TÍTULO!','w2aspeto',.93,(0xFFF2B01E,0xFFB4560F,0xFF3A1208)),
 'efeitos':('FAZ BRILHAR!','e7tudo',.8,(0xFF7A2BE0,0xFF3A1690,0xFF150A3E)),
 'pinceis':('FOGO NUM TRAÇO!','p1fogo',.8,(0xFFF0622D,0xFFA82A1C,0xFF3A0A1E)),
 'timeline':('ANIMA RÁPIDO!','u2ligar',.7,(0xFF16A88C,0xFF0B5E66,0xFF062A3A)),
 'studio':('FAZ UM FILME!','s6move',.8,(0xFFE0337A,0xFF86185E,0xFF2C0A38)),
 'exportar':('VÍDEO OU GIF?','x1exporta',.8,(0xFF2F7BF0,0xFF1C3FA8,0xFF0A1548)),
 'anuncio':('SÓ NO CELULAR!','e7tudo',.45,(0xFF4A6BFF,0xFF2A35B8,0xFF100F4A)),
 'primeira-animacao':('SUA 1ª ANIMAÇÃO','2frames',.7,(0xFFF59A1E,0xFFC2521A,0xFF4A1420))}
nome=sys.argv[1]; TIT,rec,mom,FUNDO=CAPAS[nome]
bicho=recorta('raw/filme7.ppm')
def ecra():
    d=float(subprocess.check_output(['ffprobe','-v','error','-show_entries','format=duration','-of','csv=p=0',f'raw/{rec}.mp4']))
    b=subprocess.check_output(['ffmpeg','-v','error','-ss',str(d*mom),'-i',f'raw/{rec}.mp4','-frames:v','1','-f','rawvideo','-pix_fmt','rgba','-'])
    return skia.Image.fromarray(np.frombuffer(b,np.uint8).reshape(1080,1920,4).copy(),colorType=skia.kRGBA_8888_ColorType)
def img(o): return skia.Image.fromarray(np.ascontiguousarray(o),colorType=skia.kRGBA_8888_ColorType,alphaType=skia.kUnpremul_AlphaType) if False else skia.Image.fromarray(np.ascontiguousarray(o),colorType=skia.kRGBA_8888_ColorType)
sur=skia.Surface(W,H); c=sur.getCanvas(); SO=skia.SamplingOptions(skia.CubicResampler.Mitchell())
c.scale(S,S)
grad=lambda x,y,r,cs,ps:skia.Paint(AntiAlias=True,Shader=skia.GradientShader.MakeRadial((x,y),r,cs,ps))
c.drawPaint(grad(400,420,960,list(FUNDO),[0,.45,1]))
bx,by=425,435
for i in range(20):  # raios de luz
    if i%2: continue
    p=skia.Path(); a0,a1=[(i+j)*math.pi/10+.1 for j in (0,.95)]; p.moveTo(bx,by); p.lineTo(bx+1500*math.cos(a0),by+1500*math.sin(a0)); p.lineTo(bx+1500*math.cos(a1),by+1500*math.sin(a1)); p.close(); c.drawPath(p,grad(bx,by,900,[0x40FFE070,0x00FFE070],[0,1]))
# o telefone, com o ecrã do app
SW,SH=770,433; c.save(); c.translate(bx,by); c.rotate(-4)
m=skia.Rect.MakeXYWH(-SW/2-16,-SH/2-16,SW+32,SH+32)
c.drawRoundRect(m,38,38,skia.Paint(AntiAlias=True,Color=0xB0FFFFFF,MaskFilter=skia.MaskFilter.MakeBlur(skia.kNormal_BlurStyle,26)))
c.drawRoundRect(m.makeOutset(7,7),45,45,fill(0xFFFFFF)); c.drawRoundRect(m,38,38,fill(0x0E1230))
c.save(); c.clipRRect(skia.RRect.MakeRectXY(skia.Rect.MakeXYWH(-SW/2,-SH/2,SW,SH),24,24),True); c.drawImageRect(ecra(),skia.Rect.MakeXYWH(-SW/2,-SH/2,SW,SH),skia.SamplingOptions(skia.FilterMode.kLinear,skia.MipmapMode.kLinear)); c.restore(); c.restore()
h,w=bicho.shape[:2]; by+=25; bh=330; bw=bh*w/h; R=skia.Rect.MakeXYWH(bx-bw/2,by-bh/2,bw,bh)
rgba=bicho.astype(np.float32); al=rgba[...,3:]/255; pre=np.dstack([rgba[...,:3]*al,rgba[...,3]]).astype(np.uint8)
im=skia.Image.fromarray(np.ascontiguousarray(pre),colorType=skia.kRGBA_8888_ColorType)
n=27; cell=h/n; m=max(1,round(w/cell)); small=np.zeros((n,m,4),np.uint8)  # pixel
for j in range(n):
    for i in range(m):
        q=bicho[int(j*h/n):int((j+1)*h/n),int(i*w/m):int((i+1)*w/m)].reshape(-1,4); v=q[q[:,3]>128][:,:3].astype(int)
        if len(v)<.35*len(q): continue
        d=v[v.sum(1)<190]  # o contorno ganha quando ocupa um terço; senão, a cor que mais aparece
        if len(d)<=.24*len(v): k=(v//32)@[64,8,1]; d=v[k==np.bincount(k).argmax()]
        small[j,i]=(*np.median(d,0),255)
px=skia.Image.fromarray(small,colorType=skia.kRGBA_8888_ColorType)
def halo(col,sig,k=1):
    for _ in range(k): c.drawImageRect(im,R,SO,skia.Paint(ImageFilter=skia.ImageFilters.Blur(sig,sig,input=skia.ImageFilters.ColorFilter(skia.ColorFilters.Blend(col,skia.BlendMode.kSrcIn)))))
if nome=='efeitos':
    halo(0xFFFFB020,46,2); halo(0xFFFFE45C,20,2); halo(0xFFFFFFD8,6,2)
    mid=bx+6
    c.save(); c.clipRect(skia.Rect.MakeLTRB(0,0,mid,720)); c.drawImageRect(im,R,SO); c.restore()
    c.save(); c.clipRect(skia.Rect.MakeLTRB(mid,0,1280,720)); c.drawImageRect(px,R,skia.SamplingOptions(skia.FilterMode.kNearest)); c.restore()
    c.drawRoundRect(skia.Rect.MakeXYWH(mid-3,by-bh/2-22,6,bh+44),3,3,fill(0xFFFFFF))
for x,y,r in ((32,215,18),(60,690,16),(330,700,12),(735,690,18),(1235,60,20),(1130,40,11)):  # faíscas
    p=skia.Path(); p.moveTo(x,y-r); p.quadTo(x,y,x+r,y); p.quadTo(x,y,x,y+r); p.quadTo(x,y,x-r,y); p.quadTo(x,y,x,y-r); c.drawPath(p,fill(0xFFF3B0))
# o AMATCH, com um contorno claro para saltar do fundo
def ele():
    c.save(); c.translate(1010,812); c.scale(.76,.76); amatch.draw(c,.2,'A',0,(-.75,.1),1.,1.,nod=0,tilt=-4,left=('point',-335,-330),right=('open',300,-330)); c.restore()
c.saveLayer(None,skia.Paint(ImageFilter=skia.ImageFilters.Dilate(7,7,input=skia.ImageFilters.ColorFilter(skia.ColorFilters.Blend(0xFFFFFFFF,skia.BlendMode.kSrcIn))))); ele(); c.restore(); ele()
def txt(s,x,y,z,col,ang=-3):
    f=skia.Font(XB,z); f.setEdging(skia.Font.Edging.kAntiAlias); c.save(); c.translate(x,y); c.rotate(ang)
    c.drawString(s,5,8,f,line(INK,z*.26)); c.drawString(s,0,0,f,line(INK,z*.22)); c.drawString(s,0,0,f,fill(col)); c.restore(); return f.measureText(s)
z=min(128,128*880/skia.Font(XB,128).measureText(TIT)); txt(TIT,36,62+z*.68+(20 if set(TIT)&set('ÁÃ') else 0),z,GOLD)
i=sur.makeImageSnapshot(); q=skia.Surface(1280,720); q.getCanvas().drawImageRect(i,skia.Rect.MakeWH(1280,720),SO); q.makeImageSnapshot().save(f'capa-{nome}.png',skia.kPNG)
