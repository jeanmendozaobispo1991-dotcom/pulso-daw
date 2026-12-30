(async()=>{const T=__t,V=T.VS,w=ms=>new Promise(r=>setTimeout(r,ms)),o={},paso=k=>{o.paso=k};
try{const t0=performance.now();T.PN.ok&&await T.PN.ok;V.di('buscar',1);while(!V.pr&&performance.now()-t0<9e4)await w(100);o.busca=+((performance.now()-t0)/1e3).toFixed(1);o.lista=V.l.map(z=>[z.n,z.v,z.i,z.c].join('|'));o.mal=V.mal;
const zi=V.l.find(z=>z.i&&/surge/i.test(z.n))||V.l.find(z=>z.i),ze=V.l.find(z=>!z.i);paso('instrumento');V.pone(zi);const q=T.S.ch.at(-1);await V.lista();let I=V.m.get(q.p.id);o.inst=[I&&I.ok,I&&I.mal,I&&I.lat,I&&I.sl];
const niv=async(n=60)=>{const e=T.eng,c=e.ci.get(q.id);let m=0;e.hit(q,n,e.x.currentTime+.1,.9,.8);e.hit(q,n+7,e.x.currentTime+.1,.9,.8);for(let i=0;i<40;i++){await w(30);m=Math.max(m,e.pk[c])}return+m.toFixed(4)};
await w(1500);o.nivel=await niv();paso('ventana');V.abre(q.p,'prueba');await w(5000);o.ventana=I.v;V.di('controles',I.i);await w(700);o.controles=I.c&&I.c.length;V.di('foto');await w(2500);
paso('estado');await V.junta();o.estado=(V.st.get(q.p.id)||'').length;
paso('control');if(I.c){const k=I.c.find(c=>/volume/i.test(c[1]))||I.c[0];q.p.x[k[0]]=0;q.p.y[k[0]]=k[1];T.eng.sync();await w(300);o.bajo=[k[1],await niv()];q.p.x[k[0]]=+k[2];T.eng.sync();await w(300);o.vuelve=await niv()}
paso('efecto');if(ze){V.pone(ze);await V.lista();const E=V.m.get(q.fx.at(-1).p.id);o.efecto=[ze.n,E&&E.ok,E&&E.mal,E&&E.lat];await w(1000);o.conEfecto=await niv()}
paso('exportar');T.S.pats[0].n[q.id]=[{s:0,l:4,n:60,v:.9},{s:8,l:4,n:67,v:.9}];const t1=performance.now(),b=await T.render(q.id),d=b.getChannelData(0);let s=0;for(const x of d)s+=x*x;o.exporta={seg:b.length/b.sampleRate,hz:b.sampleRate,tardo:+((performance.now()-t1)/1e3).toFixed(1),rms:+Math.sqrt(s/d.length).toFixed(4)};
paso('caida');await w(1200);o.antes=await niv();V.di('matar');await w(1500);o.cayo=I.mal||(V.m.get(q.p.id)||{}).mal;const a=T.eng.x.currentTime;await w(500);o.reloj=+(T.eng.x.currentTime-a).toFixed(2);V.abre(q.p,'x');await V.lista();await w(1500);o.volvio=await niv();o.motor=T.PN.est();o.paso='fin'}catch(e){o.error=String(e&&e.stack||e)}
chrome.webview.postMessage('prueba\t'+JSON.stringify(o))})()
