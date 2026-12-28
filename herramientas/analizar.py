"""Analiza un track y lo describe en términos de producción. Uso: ref.py archivo [bpm]"""
import sys,json,numpy as np,librosa
from scipy.signal import butter,sosfiltfilt
def an(f,bpm=None):
    y,sr=librosa.load(f,sr=22050,mono=False)
    if y.ndim==1:y=np.stack([y,y])
    m=y.mean(0);side=(y[0]-y[1])/2
    bp=lambda x,a,b:sosfiltfilt(butter(4,[a,b],'band',fs=sr,output='sos'),x)
    H=110;env=lambda x,w=2:np.sqrt(np.convolve(librosa.feature.rms(y=x,frame_length=H*w,hop_length=H)[0]**2,1,'same'))
    fps=sr/H
    lo,sn,mid,hi=bp(m,30,110),bp(m,170,280),bp(m,300,3000),bp(m,7000,10500)
    E={k:env(v) for k,v in dict(lo=lo,sn=sn,mid=mid,hi=hi,all=m).items()}
    on=librosa.onset.onset_strength(y=m,sr=sr,hop_length=H)
    if not bpm:# rejilla que mejor explica los ataques, entre 132 y 156
        o=on-on.mean();F=lambda b:abs(np.sum(o*np.exp(-2j*np.pi*np.arange(len(o))/fps*b/60)))+.5*abs(np.sum(o*np.exp(-2j*np.pi*np.arange(len(o))/fps*b/30)))
        G=np.arange(132,156,.02);bpm=float(G[np.argmax([F(b) for b in G])]);
        if abs(bpm-round(bpm))<.12:bpm=round(bpm)
    beat=60/bpm*fps;bar=beat*4;n=len(on)
    # compás: primero la fase del pulso, luego qué pulso lleva la caja (grave-medio y agudo a la vez, sin sub)
    df=lambda x:np.maximum(0,np.diff(np.log(x+1e-2*x.max()),prepend=0))
    cr=env(bp(m,2000,6500));c=np.minimum(df(E['sn']),df(cr));k=df(E['lo']);loud=np.convolve(E['all'],np.ones(int(bar))/int(bar),'same');loud=loud>np.percentile(loud,60)
    at_=lambda x,p,st:(lambda t:np.mean([x[max(0,i-1):i+3].max() for i in t]) if len(t) else 0)([i for i in np.arange(p,n-3,st).astype(int) if loud[i]])
    ps=np.arange(0,beat,.5);p0=ps[int(np.argmax([at_(on/on.max()+c+.5*k,p,beat) for p in ps]))]
    q=[at_(c,p0+(i+2)%4*beat+(bar if (i+2)%4*beat+p0<0 else 0),bar)-at_(c,p0+i*beat,bar)+.5*at_(k,p0+i*beat,bar) for i in range(4)];t0=p0+int(np.argmax(q))*beat
    if t0>bar*.97:t0-=bar
    B=int((n-t0)//bar);seg=lambda x,b:x[int(t0+b*bar):int(t0+(b+1)*bar)]
    L=np.array([20*np.log10(np.sqrt(np.mean(seg(E['all'],b)**2))+1e-6) for b in range(B)]);lowm=np.array([20*np.log10(np.sqrt(np.mean(seg(E['lo'],b)**2))+1e-6) for b in range(B)]);mm=np.array([20*np.log10(np.sqrt(np.mean(seg(E['mid'],b)**2))+1e-6) for b in range(B)])
    L2=np.array([np.median(L[max(0,i-1):i+2]) for i in range(B)]);dr=(L2>np.percentile(L,90)-2.2)&(np.array([np.median(mm[max(0,i-1):i+2]) for i in range(B)])>np.percentile(mm,90)-5);secs=[];b=0
    while b<B:
        e=b
        while e<B and dr[e]==dr[b]:e+=1
        secs.append([b,e-b,bool(dr[b])]);b=e
    big=[s for s in secs if s[2] and s[1]>=6] or [max([s for s in secs if s[2]],key=lambda s:s[1])]
    D=[b for s in big for b in range(s[0],s[0]+s[1])]
    def grid(x,N,th=.35):
        g=np.maximum(0,np.diff(np.log(x+1e-4*x.max()+1e-9),prepend=0));R=[]
        for b in D:
            v=[g[max(0,int(t0+b*bar+k*bar/N-bar/N*.22)):int(t0+b*bar+k*bar/N+bar/N*.3)].max() for k in range(N)];R.append(v)
        R=np.array(R);return R/np.percentile(R,95)
    pat=lambda G,th:''.join('x' if v>.6 else 'o' if v>.35 else '-' if v>.15 else '.' for v in (G>th).mean(0))
    # tresillo contra recto: energía de ataque en posiciones exclusivas de cada rejilla
    g=np.maximum(0,np.diff(np.log(E['mid']+1e-3*E['mid'].max()),prepend=0));at=lambda fr:np.mean([g[int(t0+b*bar+(q+fr)*beat)-1:int(t0+b*bar+(q+fr)*beat)+3].max() for b in D for q in range(4)])
    T3=(at(1/3)+at(2/3))/2;R8=at(.5);R16=(at(.25)+at(.75))/2
    # velocidad del wob: periodicidad de la envolvente de medios
    M=np.concatenate([seg(E['mid'],b) for b in D]);M=np.log(M+1e-3*M.max());M-=np.convolve(M,np.ones(int(beat*2))/int(beat*2),'same');S=np.abs(np.fft.rfft(M*np.hanning(len(M))));fr=np.fft.rfftfreq(len(M),1/fps)*60/bpm
    W={k:float(S[(fr>v*.985)&(fr<v*1.015)].max()) for k,v in {'1/4':1,'1/4T':1.5,'1/8':2,'1/8T':3,'1/16':4}.items()};s_=max(W.values());W={k:round(v/s_,2) for k,v in W.items()}
    # ducking: envolvente de medios alrededor de la caja y del kick, en dB contra el nivel del drop
    ref=np.percentile(np.concatenate([seg(E['mid'],b) for b in D]),75);duck={}
    for nm,q in(('kick (tiempo 1)',0),('caja (tiempo 3)',2)):
        duck[nm]=[round(float(np.median([20*np.log10(E['mid'][min(n-1,int(t0+b*bar+q*beat+ms/1000*fps))]/ref+1e-4) for b in D])),1) for ms in(10,40,80,120,160,200,250,300)]
    P=np.abs(librosa.stft(m,n_fft=4096))**2;ff=librosa.fft_frequencies(sr=sr,n_fft=4096);tm=np.arange(P.shape[1])*1024*fps/sr;ok=np.isin(((tm-t0)//bar).astype(int),D);sp=P[:,ok].mean(1);bd={k:float(sp[(ff>=a)&(ff<z)].sum()) for k,(a,z) in {'sub 30-70':(30,70),'grave 70-150':(70,150),'bajo-medio 150-400':(150,400),'medio 400-1.5k':(400,1500),'presencia 1.5-5k':(1500,5000),'aire 5-11k':(5000,11000)}.items()};tt=sum(bd.values())
    lowp=sp[(ff>=30)&(ff<=110)];pk=float(ff[(ff>=30)&(ff<=110)][lowp.argmax()])
    dd=np.concatenate([np.arange(int((t0+b*bar)*H),int((t0+(b+1)*bar)*H)) for b in D]);dd=dd[dd<len(m)]
    # repetición: parecido entre compases separados 1,2,4,8
    V=np.array([np.interp(np.linspace(0,1,96),np.linspace(0,1,len(seg(E['mid'],b))),seg(E['mid'],b)) for b in D]);V=(V-V.mean(1,keepdims=True))/(V.std(1,keepdims=True)+1e-9);rep={k:round(float(np.mean([(V[i]*V[i+k]).mean() for i in range(len(V)-k) if D[i+k]==D[i]+k])),2) for k in(1,2,4,8) if len(V)>k}
    return{'bpm':round(bpm,2),'compases':B,'drops [compás, largo]':[[s[0]+1,s[1]] for s in big],'nivel por 4 compases dB':[round(float(L[i:i+4].mean()),1) for i in range(0,B,4)],
     'caja 16':pat(grid(E['sn'],16),.45),'kick/sub 16':pat(grid(E['lo'],16),.45),'bajo en 12 (tresillo)':pat(grid(E['mid'],12),.4),'bajo en 16 (recto)':pat(grid(E['mid'],16),.4),'hats 12':pat(grid(E['hi'],12),.4),
     'fuerza tresillo/corchea/semi':[round(float(v),2) for v in(T3,R8,R16)],'wob':W,'medios tras el golpe dB a 10,40,80,120,160,200,250,300 ms':duck,'espectro del drop dB':{k:round(float(10*np.log10(v/tt)),1) for k,v in bd.items()},'nota del sub':librosa.hz_to_note(pk),'RMS drop dB':round(20*np.log10(np.sqrt(np.mean(m[dd]**2))),1),'cresta dB':round(20*np.log10(np.abs(m[dd]).max()/np.sqrt(np.mean(m[dd]**2))),1),'ancho estéreo dB':round(20*np.log10(np.sqrt(np.mean(side[dd]**2))/np.sqrt(np.mean(m[dd]**2))+1e-6),1),'repetición a 1,2,4,8 compases':rep}
if __name__=='__main__':
    for f in sys.argv[1:]:
        print('=====',f)
        for k,v in an(f).items():print(f'{k}:',str(v).replace('np.float64',''))
