# Corta uma narração inteira (uma só gravação) nas cenas do guião: python parte.py <áudio> <guião> [velocidade] [cena, se a gravação for só dela]
# Escolhe os silêncios que melhor batem com o tamanho de cada fala e escreve falas/<guião>-<i>.wav e .txt (sons para a boca).
import sys,subprocess,numpy as np,soundfile as sf
sys.path.insert(0,'.'); from guioes import V
src,N=sys.argv[1:3]; vel=sys.argv[3] if len(sys.argv)>3 else '1'; so=int(sys.argv[4]) if len(sys.argv)>4 else None
subprocess.run(['ffmpeg','-loglevel','error','-y','-i',src,'-af',f'atempo={vel}','-ac','1','-ar','48000','falas/tudo.wav'],check=True)
a,s=sf.read('falas/tudo.wav',dtype='float32'); h=s//100
e=np.array([np.sqrt((a[i:i+h]**2).mean()) for i in range(0,len(a)-h,h)]); on=e>np.percentile(e,95)*.10
z=np.nonzero(on)[0]; b,f=z[0],z[-1]+1; gaps=[];i=b
while i<f:
    if not on[i]:
        j=i
        while not on[j]: j+=1
        if j-i>=12: gaps.append((i,j))
        i=j
    else: i+=1
say=[c[0] for c in V[N]] if so is None else [V[N][so][0]]; w=np.array([len(q)+6*sum(q.count(p) for p in '.!?:,') for q in say],float); w=w/w.sum()*(f-b)
# programação dinâmica: cena k acaba no silêncio g
G=[(b,b)]+gaps+[(f,f)]; n=len(say); INF=1e18; D=np.full((n+1,len(G)),INF); P=np.zeros((n+1,len(G)),int); D[0,0]=0
for k in range(1,n+1):
    for g in range(1,len(G)):
        if (g==len(G)-1)!=(k==n): continue
        for p in range(g):
            if D[k-1,p]<INF:
                d=G[g][0]-G[p][1]; c=D[k-1,p]+(np.log(max(d,1)/w[k-1])*4)**2-(0 if k==n else min(G[g][1]-G[g][0],90)*.06)
                if c<D[k,g]: D[k,g]=c;P[k,g]=p
g=len(G)-1; cut=[g]
for k in range(n,0,-1): g=P[k,g]; cut.append(g)
cut=cut[::-1]
from kokoro_onnx import Kokoro
tk=Kokoro('../voz/kokoro-v1.0.onnx','../voz/voices-v1.0.bin').tokenizer
for k in range(n):
    x,y=G[cut[k]][1],G[cut[k+1]][0]; q=a[max(0,(x-3)*h):(y+6)*h].copy(); m=240; q[:m]*=np.linspace(0,1,m); q[-m*4:]*=np.linspace(1,0,m*4)
    sf.write(f'falas/{N}-{k+(so or 0)}.wav',q,s); open(f'falas/{N}-{k+(so or 0)}.txt','w').write(tk.phonemize(say[k].replace('AMATCH','Amatch'),'pt-br')); print(k,round(len(q)/s,2),'s; pausa',(G[cut[k+1]][1]-y)/100)
