"""Oído: modelo de cómo se percibe un sonido.
1) reparte el audio en 28 bandas de un tercio de octava, 2) lo que suena fuerte tapa a sus vecinas y a lo que viene justo después,
3) pasa cada banda por las curvas isofónicas ISO 226 (fonios) y a sonios (el doble de sonios = se siente el doble de fuerte)."""
import numpy as np,soundfile as sf,sys
from scipy.signal import butter,sosfilt,sosfiltfilt
F=np.array([20,25,31.5,40,50,63,80,100,125,160,200,250,315,400,500,630,800,1000,1250,1600,2000,2500,3150,4000,5000,6300,8000,10000,12500])
AF=np.array([.532,.506,.480,.455,.432,.409,.387,.367,.349,.330,.315,.301,.288,.276,.267,.259,.253,.250,.246,.244,.243,.243,.243,.242,.242,.245,.254,.271,.301])
LU=np.array([-31.6,-27.2,-23,-19.1,-15.9,-13,-10.3,-8.1,-6.2,-4.5,-3.1,-2,-1.1,-.4,0,.3,.5,0,-2.7,-4.1,-1,1.7,2.5,1.2,-2.1,-7.1,-11.2,-10.7,-3.1])
TF=np.array([78.5,68.7,59.5,51.1,44,37.5,31.5,26.5,22.1,17.9,14.4,11.4,8.6,6.2,4.4,3,2.2,2.4,3.5,1.7,-1.3,-4.2,-6,-5.4,-1.5,6,12.6,13.9,12.3])
def fon(L):# nivel por banda (dB SPL) -> fonios
    B=(.4*10**((L+LU)/10-9))**AF-(.4*10**((TF+LU)/10-9))**AF+.005135
    return np.where(L>TF,40*np.log10(np.maximum(B,1e-9))+94,0)
son=lambda p:np.where(p>=40,2**((p-40)/10),(np.maximum(p,0)/40)**2.642)
CAL=100. # un tono a tope digital = 100 dB SPL: volumen alto de audífonos
SR=44100;H=441
SOS=[butter(3,[f/2**(1/6),min(f*2**(1/6),SR*.49)],'band',fs=SR,output='sos') for f in F]
CH=[('entero',None),('celular',butter(4,220,'high',fs=SR,output='sos')),('audífonos chicos',butter(2,55,'high',fs=SR,output='sos'))]
def bandas(m):# energía por banda cada 10 ms
    o=[]
    for f,s in zip(F,SOS):
        z=sosfilt(s,m)**2;n=len(z)//H;o.append(z[:n*H].reshape(n,H).mean(1)*2)
    return np.array(o).T
z=13*np.arctan(.00076*F)+3.5*np.arctan((F/7500)**2)# posición en el oído interno (bark)
def tapa(E):# enmascaramiento: hacia agudos cae ~12 dB por bark, hacia graves ~27; y se apaga en unos 150 ms
    d=z[None]-z[:,None];K=10**(np.where(d>=0,-12*d,27*d)/10);S=E@K
    r=10**(-.35)
    for i in range(1,len(S)):S[i]=np.maximum(S[i],S[i-1]*r)
    return S
def sonios(E,X=None):# E lo que suena; X todo lo demás (para saber cuánto se oye dentro de la mezcla)
    T=son(fon(10*np.log10(E+1e-12)+CAL))
    if X is not None:T=T*E/(E+.6*tapa(X)+1e-12)
    M=T.max(1);return M+.15*(T.sum(1)-M),T
def suave(N):# el oído tarda unos 20 ms en notar un golpe y 50 en soltarlo
    o=N.copy()
    for i in range(1,len(o)):o[i]=o[i-1]+(N[i]-o[i-1])*(.37 if N[i]>o[i-1] else .18)
    return o
def drop(x,t0,n,beat=.4):
    m=x.mean(1);R={};bar=4*beat;seg=m[int((t0-.4)*SR):int((t0+n*bar+.1)*SR)]
    for nm,s in CH:
        y=seg if s is None else sosfilt(s,seg);E=bandas(y);E=np.maximum(E,tapa(E)*.0);N,T=sonios(E);N=suave(N);T_=np.array([suave(T[:,i]) for i in range(len(F))]).T
        at=lambda b,off,ln:slice(int(round((.4+b*bar+off)*100)),int(round((.4+b*bar+off+ln)*100)))
        pk=lambda V,off,ln:np.median([V[at(b,off,ln)].max() for b in range(n)]);nh=lambda lo,hi:T_[:,(F>=lo)&(F<=hi)].sum(1)
        r=dict(total=float(np.median([N[at(b,0,bar)].mean() for b in range(n)])),golpe_kick=pk(N,0,.09),golpe_caja=pk(N,2*beat,.12),bajo=pk(N,beat+.03,.2))
        r['caja_medios']=pk(nh(400,6300),2*beat,.05);r['bajo_medios']=pk(nh(400,6300),beat+.03,.2);r['kick_cuerpo']=pk(nh(40,125),0,.09)
        r['sub']=float(np.median([nh(25,160)[at(b,beat+.2,.17)].mean() for b in range(n)]));r['resto']=float(np.median([nh(200,12500)[at(b,beat+.05,.2)].mean() for b in range(n)]))
        R[nm]=r
    q=np.concatenate([m[int((t0+b*bar+.004)*SR):int((t0+b*bar+.05)*SR)] for b in range(n)]);R['cresta_kick']=float(np.median([20*np.log10(abs(c).max()/np.sqrt((c**2).mean())) for c in np.array_split(q,n)]))
    s=[]
    for b in range(n):
        c=m[int((t0+b*bar+.004)*SR):int((t0+b*bar+.05)*SR)];X=np.abs(np.fft.rfft(c*np.hanning(len(c)),8192))**2;f=np.fft.rfftfreq(8192,1/SR);s.append(10*np.log10(X[(f>200)&(f<1200)].sum()/X[(f>35)&(f<110)].sum()))
    R['suciedad_kick']=float(np.median(s));return R
def juicio(R,Q):# R mía, Q referencia
    a,b=R['entero'],Q['entero'];pc=lambda x,y:round(100*x/y)
    o={'fuerza total':pc(a['total'],b['total']),'golpe del kick':pc(a['golpe_kick'],b['golpe_kick']),'golpe de la caja':pc(a['golpe_caja'],b['golpe_caja']),'ataque de caja (medios)':pc(a['caja_medios'],b['caja_medios']),'bajos (medios)':pc(a['bajo_medios'],b['bajo_medios']),'sub, equipo completo':pc(a['sub'],b['sub']),'sub, celular':pc(R['celular']['sub'],Q['celular']['sub']),'sub vs resto, celular':round(R['celular']['sub']/R['celular']['resto']/(Q['celular']['sub']/Q['celular']['resto'])*100),'caja vs bajo':round(a['golpe_caja']/a['bajo']/(b['golpe_caja']/b['bajo'])*100)}
    return o,R['cresta_kick'],R['suciedad_kick']
if __name__=='__main__':
    # uso: oido.py mio.wav seg_drop referencia.wav seg_drop bpm
    a,ta,b,tb,bpm=sys.argv[1:];L=lambda f:sf.read(f)[0];q=60/float(bpm)
    from forma import compas;tb=compas(L(b),float(tb),8,4*q) # inicio exacto: 40 ms de error esconden el ataque
    o,cr,su=juicio(drop(L(a),float(ta),8,q),drop(L(b),float(tb),3,q))
    print('100 = se siente igual que la referencia');[print(f'{k:26}{v:6}') for k,v in o.items()];print(f'cresta del kick {cr:.1f} dB, suciedad {su:.0f} dB')
