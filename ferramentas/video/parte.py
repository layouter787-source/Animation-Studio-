# Corta uma narração inteira (uma só gravação) nas cenas do guião: python parte.py <áudio> <guião> [velocidade] [cena, se a gravação for só dela]
# Escolhe os silêncios pelas palavras que se ouvem (sherpa-onnx, whisper base) e escreve falas/<guião>-<i>.wav e .txt (sons para a boca).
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
say=[c[0] for c in V[N]] if so is None else [V[N][so][0]]; n=len(say)
# ouve-se cada pedaço entre silêncios (transcrição) e escolhem-se os cortes em que o que se ouve mais se parece com cada fala
import sherpa_onnx,unicodedata,difflib
m='../voz/sherpa-onnx-whisper-base/base-'
rec=sherpa_onnx.OfflineRecognizer.from_whisper(encoder=m+'encoder.int8.onnx',decoder=m+'decoder.int8.onnx',tokens=m+'tokens.txt',language='pt',num_threads=4)
def ouve(x,y):
    q=a[max(0,x-8)*h:(y+8)*h]; q=np.interp(np.arange(0,len(q),s/16000),np.arange(len(q)),q).astype('float32'); t=rec.create_stream(); t.accept_waveform(16000,q); rec.decode_stream(t); return t.result.text
def limpa(t): return ''.join(c for c in unicodedata.normalize('NFD',t.lower()) if c.isalnum())
G=[(b,b)]+[g for g in gaps if g[1]-g[0]>=16]+[(f,f)]; INF=1e18; D=np.full((n+1,len(G)),INF); P=np.zeros((n+1,len(G)),int); D[0,0]=0
bits=[limpa(ouve(G[i][1],G[i+1][0])) for i in range(len(G)-1)]; alvo=[limpa(q) for q in say]
for k in range(1,n+1):
    for g in range(k,len(G)):
        if (g==len(G)-1)!=(k==n): continue
        for p in range(k-1,g):
            if D[k-1,p]<INF:
                t=''.join(bits[p:g]); c=D[k-1,p]+len(alvo[k-1])*(1-difflib.SequenceMatcher(None,t,alvo[k-1],False).ratio())
                if c<D[k,g]: D[k,g]=c;P[k,g]=p
g=len(G)-1; cut=[g]
for k in range(n,0,-1): g=P[k,g]; cut.append(g)
cut=cut[::-1]
from kokoro_onnx import Kokoro
tk=Kokoro('../voz/kokoro-v1.0.onnx','../voz/voices-v1.0.bin').tokenizer
for k in range(n):
    x,y=G[cut[k]][1],G[cut[k+1]][0]; q=a[max(0,(x-3)*h):(y+6)*h].copy(); m=240; q[:m]*=np.linspace(0,1,m); q[-m*4:]*=np.linspace(1,0,m*4)
    sf.write(f'falas/{N}-{k+(so or 0)}.wav',q,s); open(f'falas/{N}-{k+(so or 0)}.txt','w').write(tk.phonemize(say[k].replace('AMATCH','Amatch'),'pt-br')); print(k,f'{difflib.SequenceMatcher(None,"".join(bits[cut[k]:cut[k+1]]),alvo[k],False).ratio():.2f}',round(len(q)/s,2),'s; pausa',(G[cut[k+1]][1]-y)/100)
