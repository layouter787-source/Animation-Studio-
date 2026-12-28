import re,sys,os,json,hashlib,numpy as np,soundfile as sf
sys.path.insert(0,'.'); from guioes import V
from kokoro_onnx import Kokoro
k=Kokoro('../voz/kokoro-v1.0.onnx','../voz/voices-v1.0.bin'); os.makedirs('falas',exist_ok=True)
SAY={'AMATCH':'Amatch','GIF':'guifi','Animation Studio':'Animêichon Stúdio'}
for n,cs in V.items():
    T=0
    for i,c in enumerate(cs):
        s=c[0]
        for a,b in SAY.items(): s=s.replace(a,b)
        a,r=k.create(s,voice='pm_alex',speed=1.1,lang='pt-br')
        e=np.abs(a)>.012; z=np.nonzero(e)[0]; a=a[max(0,z[0]-400):z[-1]+1800]; sf.write(f'falas/{n}-{i}.wav',a,r); open(f'falas/{n}-{i}.txt','w').write(k.tokenizer.phonemize(s,'pt-br')); T+=len(a)/r+.22
    print(n,round(T,1))
print(k.tokenizer.phonemize('guifi, Animêichon Stúdio, play','pt-br'))
