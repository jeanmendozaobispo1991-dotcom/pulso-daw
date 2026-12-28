"""Forma de los golpes: complementa al oído. Mide con ventana de 2 ms dónde empieza cada golpe, cuánto ataque trae,
cuánto dura el cuerpo y cómo cambia su espectro (las mismas bandas de un tercio de octava del espectrómetro) desde el click hasta que se apaga."""
import numpy as np
from scipy.signal import butter,sosfiltfilt
SR=44100;T=np.array([0,2,4,6,8,10,14,18,24,30,38,46,54,62,70,80,90,100,115,130,145,160,180,200,230,260])
BF=[('grave',(30,200)),('medios',(200,2000)),('agudos',(2000,6500)),('aire',(6500,16000))];_S=[butter(3,b,'band',fs=SR,output='sos') for _,b in BF]
def inicio(x,t,w=.06):# busca el salto más fuerte de agudos cerca de t
    m=x.mean(1) if x.ndim>1 else x;i=int((t-w)*SR);y=sosfiltfilt(butter(3,2500,'high',fs=SR,output='sos'),m[max(0,i-2000):i+int(2*w*SR)+2000])**2
    h=44;e=10*np.log10(np.array([y[k:k+h].mean() for k in range(0,len(y)-h,h)])+1e-7);d=np.array([e[k:k+3].mean()-e[k-8:k].mean() for k in range(8,len(e)-3)]);k=int(d.argmax())+8
    return (max(0,i-2000)+k*h)/SR
def compas(x,t0,n,bar):return t0+float(np.median([inicio(x,t0+b*bar)-(t0+b*bar) for b in range(n)]))
def forma(x,t0,n,bar,off=0):# dB por banda en cada instante T, mediana de n compases
    m=x.mean(1);R=[]
    for b in range(n):
        i=int((t0+b*bar+off)*SR);s=np.zeros(int(.34*SR));a=max(0,i-int(.03*SR));z=m[a:i+int(.31*SR)];s[len(s)-len(z):]=z if len(z)<=len(s) else z[:len(s)];o=int(.03*SR)
        R.append([[20*np.log10(np.abs(y[o+int(t*44.1):o+int((t+(8 if k==0 else 3))*44.1)]).max()+1e-3) for t in T] for k,y in enumerate(sosfiltfilt(q,s) for q in _S)])
    return np.median(R,0)
V=[(0,8),(8,30),(30,70),(70,130),(130,170),(170,260)];FC=1000*2**(np.arange(-14,13)/3)
def espectros(x,t0,n,bar,off=0):# tercios de octava en cada tramo del golpe
    m=x.mean(1);O=[]
    for a,b in V:
        L=[]
        for k in range(n):
            i=int((t0+k*bar+off+a/1000)*SR);z=m[i:i+int((b-a)/1000*SR)];X=np.abs(np.fft.rfft(z*np.hanning(len(z)),16384))**2/(np.hanning(len(z))**2).sum()/len(z)*2*len(z)/SR*100;f=np.fft.rfftfreq(16384,1/SR)
            L.append([10*np.log10(X[(f>=c/2**(1/6))&(f<c*2**(1/6))].sum()+1e-7) for c in FC])
        O.append(np.median(L,0))
    return np.array(O)
def resumen(F):# números que se entienden
    g=F[0];p=g.max();k=int(g.argmax());c=next((T[i] for i in range(k,len(T)) if g[i]<p-6),999);h=next((T[i] for i in range(k,len(T)) if g[i]<p-12),999)
    A=lambda b:F[b][T<=6].max();return dict(ataque_medios=round(A(1),1),ataque_agudos=round(A(2),1),ataque_aire=round(A(3),1),cuerpo_dB=round(p,1),cuerpo_hasta_ms=int(c),hueco_ms=int(h),hueco_dB=round(g[(T>=100)&(T<=160)].min()-p,1))
if __name__=='__main__':
    # uso: forma.py mio.wav seg_drop referencia.wav seg_drop bpm   (el inicio exacto de la referencia se busca solo)
    import sys,soundfile as sf
    a,ta,b,tb,bpm=sys.argv[1:];q=60/float(bpm);x=sf.read(a)[0];y=sf.read(b)[0];B=compas(y,float(tb),8,4*q);print('inicio real de la referencia: %.4f'%B)
    for n,o in(('KICK',0),('CAJA',2*q)):
        for k,z,t in(('referencia',y,B),('mio',x,float(ta))):print(n,k,{i:float(v) for i,v in resumen(forma(z,t,8,4*q,o)).items()})
