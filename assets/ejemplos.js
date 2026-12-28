/* Canciones de ejemplo de Pulso. Todas son originales. Se carga solo al abrir la lista de ejemplos.
 Cada canción son canales, patrones de 4 compases y un arreglo donde cada palabra es un bloque de 4 compases. */
{
const NOTE={C:0,D:2,E:4,F:5,G:7,A:9,B:11},mn=s=>{const m=/^([A-G])([#b]?)(-?\d)$/.exec(s);if(!m)throw Error('nota '+s);return NOTE[m[1]]+(m[2]=='#'?1:m[2]=='b'?-1:0)+(+m[3]+1)*12};
const VEL={x:.9,o:.65,'-':.4},cat=(b,f)=>{b=b.replace(/\s/g,'');while(b.length<64)b+=b;return f?b.slice(0,64-f.replace(/\s/g,'').length)+f.replace(/\s/g,''):b.slice(0,64)};
/* ritmo: x fuerte, o medio, - suave; f cambia el final */
const D=(b,f)=>[...cat(b,f)].flatMap((c,s)=>VEL[c]?[{s,l:1,n:60,v:VEL[c]}]:[]);
/* melodía: nota:largo, + une acordes, . es silencio, ! más fuerte, , más suave */
const q=(t,r=1)=>{const o=[];let s=0;for(let i=0;i<r;i++)for(const w of t.trim().split(/\s+/)){let[a,l]=w.split(':');l=+l||1;let v=.75;if(a.endsWith('!')){v=.92;a=a.slice(0,-1)}if(a.endsWith(',')){v=.55;a=a.slice(0,-1)}if(a!='.')for(const n of a.split('+'))o.push({s,l,n:mn(n),v});s+=l}if(s!=64)throw Error('dura '+s+': '+t.slice(0,40));return o};
/* acordes, uno por compás, con un ritmo; g es cuánto dura cada golpe */
const ac=(c,b,g=.9,tr=0)=>{const p=cat(b),o=[];for(let s=0;s<64;s++)if(VEL[p[s]]){let l=1;while(s+l<64&&(s+l)%16&&p[s+l]=='.')l++;for(const n of c[s>>4].split(' '))o.push({s,l:Math.max(.5,l*g),n:mn(n)+tr,v:VEL[p[s]]*.85})}return o};
/* arpegio: dígitos = nota del acorde, letras mayúsculas = una octava arriba */
const ar=(c,b,l=1,tr=0)=>[...cat(b)].flatMap((k,s)=>{const i='0123456ABCDEFG'.indexOf(k);if(i<0)return[];const a=c[s>>4].split(' ');return[{s,l,n:mn(a[i%7%a.length])+(i>6?12:0)+tr,v:s%4?.6:.8}]});
/* bajo: x raíz, o octava, 5 quinta, 7 séptima, u octava abajo */
const ba=(r,b,g=.8)=>{const T={x:0,o:12,5:7,7:10,u:-12},p=cat(b),o=[];for(let s=0;s<64;s++)if(T[p[s]]!==undefined){let l=1;while(s+l<64&&(s+l)%16&&p[s+l]=='.')l++;o.push({s,l:Math.max(.5,l*g),n:mn(r[s>>4])+T[p[s]],v:.85})}return o};
const RV=(a,z=.5)=>['rev',{a,z}],DL=(a,t=3,f=.4)=>['dly',{a,f,t}],DK_=(a,l=1,s='',t=4,h=.05,c=1.3)=>['duk',{a,l,h,c,t,s}],HP=c=>['fil',{t:'highpass',c:Math.log2(c),q:.7}],LP=c=>['fil',{t:'lowpass',c:Math.log2(c),q:.7}];
/* curva de ducking con la forma del kick */
const KD=[[0,.04,0],[.1,.42,0],[.2,.7,0],[.35,.9,0],[.6,1,0],[1,1,0]];
const X4='x...x...x...x...';
/* tresillos: 12 letras por compás, 48 en total; t3 las estira a la rejilla de 16 */
const r3=x=>Math.round(x*192)/192,c3=b=>{b=b.replace(/\s/g,'');while(b.length<48)b+=b;return b.slice(0,48)},D3=b=>[...c3(b)].flatMap((c,s)=>VEL[c]?[{s:r3(s*4/3),l:1,n:60,v:VEL[c]}]:[]);
/* bajo en tresillos: x raíz, o octava, 5 quinta, 7 séptima, s medio tono arriba; '_' alarga la nota */
const b3=(r,b,g=.85)=>{const T={x:0,o:12,5:7,7:10,s:1,3:3},p=c3(b),o=[];for(let s=0;s<48;s++)if(T[p[s]]!==undefined){let l=1;while(p[s+l]=='_')l++;o.push({s:r3(s*4/3),l:r3(l*4/3*g),n:mn(r[s/12|0])+T[p[s]],v:.85})}return o};
/* bajo recto con '_' para alargar: deja silencios de verdad */
const b4=(r,b,g=.92)=>{const T={x:0,o:12,5:7,7:10,s:1,3:3},p=[...b.replace(/\s/g,'')],o=[];if(p.length!=64)throw Error('b4 '+p.length);for(let s=0;s<64;s++)if(T[p[s]]!==undefined){let l=1;while(p[s+l]=='_')l++;o.push({s,l:l*g,n:mn(r[s>>4])+T[p[s]],v:.85})}return o};
/* corta en el paso z: el silencio antes del drop */
const cut=(a,z=56)=>a.filter(n=>n.s<z).map(n=>({...n,l:Math.min(n.l,z-n.s)}));
/* subida: el kick y la caja se doblan y la caja va subiendo de tono */
const UPK='x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. x.x.x.x.........',UK=()=>D(UPK).map(n=>({...n,v:.35+n.s*.006})),UPS=D('x...x...x...x... x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x. xxxxxxxx........').map(n=>({...n,n:60+Math.round(n.s/6),v:.35+n.s*.007})),CR='x...............................................................';

const SONGS=[
/* ------------------------------------------------------------------ */
{n:'Terraza',g:'House',bpm:124,sw:.14,d:'Piano, bajo saltarín y palmas',
c:{kick:['4:House redondo','kick',{p:{f:55}}],clap:['4:Palma 909','clap',{fx:[RV(.18,.3)]}],ch:['4:Cerrado 909','hat'],oh:['4:Abierto 909','oh',{p:{d:.24}}],sh:['4:Shaker','hat',{pan:.25}],rim:['4:Rim','perc',{pan:-.3,fx:[DL(.2)]}],
 bajo:['2:Goma','bass'],piano:['3:House','chord',{fx:[RV(.2)]}],pad:['2:Aurora','pad'],lead:['2:Cristal','lead',{fx:[DL(.28),RV(.3)]}],sube:['2:Despegue','fx']},
bus:[['Batería',['clap','ch','oh','sh','rim'],[['cmp',{a:.3,g:1}]]],['Música',['piano','pad','lead'],[DK_(.62,.8)]]],
fx:{bajo:[DK_(.9,.7,'kick')]},
p:(A=['A3 C4 E4 A4','A3 C4 F4 A4','G3 C4 E4 G4','G3 B3 D4 G4'],R=['A1','F1','C2','G1'])=>({
 K:['Kick',{kick:D(X4)}],KF:['Kick corte',{kick:D(X4,'x...x...x.......')}],
 H1:['Hats',{ch:D('..-...-...-...-.'),oh:D('..x...x...x...x.')}],H2:['Hats y palmas',{clap:D('....x.......x...'),oh:D('..x...x...x...x.'),ch:D('x-.-x-.-x-.-x-.-'),sh:D('-o-o-o-o-o-o-o-o')}],
 H3:['Groove lleno',{clap:D('....x.......x...','....x.......x..x'),oh:D('..x...x...x...x.'),ch:D('x-.-x-.-x-.-x-.-'),sh:D('-o-o-o-o-o-o-o-o'),rim:D('...x..o......o..')}],
 RO:['Redoble',{clap:D('x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxxxxxx....')}],
 B:['Bajo',{bajo:ba(R,'..x..xo...x..ox.')}],B0:['Bajo simple',{bajo:ba(R,'..x...x...x...x.')}],
 P:['Piano',{piano:ac(A,'x..x..x...x..x..',.7)}],PB:['Piano pausa',{piano:ac(A,'x.....x.........',1)}],
 A:['Colchón',{pad:ac(['A3 C4 E4 G4','A3 C4 G4','G3 C4 E4','G3 B3 D4 G4'],'x...............',1)}],
 L:['Melodía',{lead:q('.:2 E5:2 G5:2 A5:4 G5:2 E5:4 .:2 C5:2 E5:2 F5:4 E5:2 C5:4 .:2 E5:2 G5:2 C6:4 B5:2 G5:4 .:2 D5:2 G5:2 B5:3 A5:3 G5:4')}],
 L2:['Melodía alta',{lead:q('A5:3 G5:3 E5:2 .:2 E5:2 G5:4 A5:3 C6:3 A5:2 .:2 F5:2 A5:4 G5:3 E5:3 C5:2 .:2 E5:2 G5:4 B5:3 A5:3 G5:2 .:2 D5:2 E5:4')}],
 S:['Subida',{sube:q('A3:64')}]}),
a:{Kick:'K K K KF K K . . K K K K K K',Hats:'H1 H1 H2 H2 H3 H3 . RO H3 H3 H3 H3 H2 H1',Bajo:'. B0 B0 B0 B B . . B B B B B0 .',Piano:'. . P P P P PB P P P P P P .','Colchón':'. . . . A A A A . . A A . .','Melodía':'. . . . . . L . L L2 L L2 . .',Efectos:'. . . S . . . S . . . . . .'},
au:[['piano','p.br',[[8,-.8],[16,.4]]],['pad','fx.rev.a',[[24,.3],[31.9,.7],[32,.3]]]]},
/* ------------------------------------------------------------------ */
{n:'Medianoche',g:'Deep house',bpm:120,sw:.2,d:'Acordes suaves y piano íntimo',
c:{kick:['4:House redondo','kick',{p:{f:49,cl:.15}}],clap:['4:Sala','clap'],ch:['4:Cerrado 808','hat',{pan:-.1}],oh:['4:Abierto 808','oh',{p:{d:.2}}],sh:['4:Shaker','hat',{pan:.3}],rim:['4:Rim','perc',{pan:-.35,fx:[DL(.3),RV(.25)]}],
 bajo:['2:Sub limpio','bass'],ep:['2:Piano FM','chord',{fx:[DL(.18),RV(.25)]}],pad:['2:Océano','pad'],piano:['3:Íntimo','lead',{fx:[RV(.35,.7),DL(.15)]}],pluck:['2:Gotas','arp',{pan:.2,fx:[DL(.35),RV(.3)]}]},
bus:[['Batería',['clap','ch','oh','sh','rim'],[['cmp',{a:.25,g:1}]]],['Música',['ep','pad','pluck'],[DK_(.7,.9,'kick',4,0,.8)]]],
fx:{bajo:[DK_(.85,.75,'kick')]},
p:(A=['Eb3 G3 Bb3 D4','G3 Bb3 C4 Eb4','Ab3 C4 Eb4 G4','F3 Bb3 D4 G4'],R=['C2','Ab1','F1','G1'])=>({
 K:['Kick',{kick:D(X4)}],
 H1:['Hats',{ch:D('..o...o...o...o.'),sh:D('-.-o-.-o-.-o-.-o')}],H2:['Groove',{clap:D('....x.......x...'),ch:D('..o..-o...o..-o.'),oh:D('......x.......x.'),sh:D('-.-o-.-o-.-o-.-o')}],H3:['Groove lleno',{clap:D('....x.......x...','....x.......x.o.'),ch:D('.-o..-o-..o..-o.'),oh:D('......x.......x.'),sh:D('-.-o-.-o-.-o-.-o'),rim:D('...o......o.....')}],
 B:['Bajo',{bajo:q('C2:3 .:3 C2:2 Eb2:2 .:2 G1:2 Bb1:2 Ab1:3 .:3 Ab1:2 C2:2 .:2 Eb2:4 F1:3 .:3 F1:2 Ab1:2 .:2 C2:4 G1:3 .:3 G1:2 Bb1:2 .:2 D2:2 B1:2')}],
 E:['Acordes',{ep:ac(A,'x..x......x.....',.8)}],E2:['Acordes 2',{ep:ac(A,'x..x...o..x..o..',.7)}],
 A:['Colchón',{pad:ac(A,'x...............',1)}],
 P:['Piano',{piano:q('.:4 G4:2 Bb4:2 D5:6 C5:2 .:4 Eb5:2 D5:2 C5:4 Bb4:4 .:4 C5:2 Eb5:2 G5:6 F5:2 D5:6 Bb4:2 G4:8')}],P2:['Piano 2',{piano:q('G5:3 D5:3 Bb4:2 G4:8 Eb5:3 D5:3 C5:2 G4:4 Bb4:4 Ab4:2 C5:2 Eb5:2 G5:2 F5:3 Eb5:3 C5:2 D5:10 .:2 D5,:2 F5,:2')}],
 G:['Gotas',{pluck:ar(['C4 Eb4 G4 D5','C4 Eb4 G4 Bb4','C4 F4 Ab4 Eb5','D4 F4 Bb4 D5'],'0..2..3...1..2..')}]}),
a:{Kick:'K K K K K . . K K K K K .',Hats:'H1 H2 H2 H3 H3 H1 . H3 H3 H3 H3 H2 .',Bajo:'. . B B B . . B B B B B .',Acordes:'. E E E E2 E E E2 E2 E2 E2 E .','Colchón':'. . . A A A A . A A A . A',Piano:'. . . . . P P2 . P P2 P P2 P',Gotas:'. . . . G G . . G G G G G'},
au:[['ep','LOG',[[4,7.5],[16,12],[20,12],[24,8.5],[28,12.5]]],['pluck','vol',[[16,.05],[20,1,'r'],[52,1,'r']]]]},
/* ------------------------------------------------------------------ */
{n:'Bodega',g:'Techno',bpm:134,sw:0,d:'Kick con retumbo por ruteo y línea ácida',
c:{kick:['4:Techno','kick',{p:{f:46.25,d:.3}}],clap:['4:Palma 909','clap',{fx:[RV(.25,.4)]}],ch:['4:Cerrado 909','hat'],oh:['4:Abierto 909','oh',{p:{d:.2}}],lata:['4:Lata','perc',{pan:.3,fx:[DL(.3)]}],tom:['4:Lo-fi','perc',{p:{f:92,d:.18},pan:-.2}],
 acid:['Ácido','lead',{fx:[['dst',{a:.35,x:.6}],DL(.25),RV(.15)]}],stab:['Stab','chord',{fx:[DL(.4),RV(.4,.8)]}],maq:['2:Máquina','fxl',{fx:[RV(.4,.8)]}],pad:['2:Océano','pad'],sube:['2:Despegue','fx']},
bus:[['Retumbo',[],[RV(1,.55),LP(140),['dst',{a:.35,x:.6}],DK_(1,.85,'kick',4,.12,1)],{role:'rumble',send:{kick:.75}}],['Tops',['clap','ch','oh','lata','tom'],[['cmp',{a:.35,g:1}]]],['Synths',['acid','stab','maq','pad'],[DK_(.6,.7,'kick')]]],fx:{},
p:(A=['F#3 A3 C#4 E4','F#3 A3 C#4 E4','F#3 A3 C#4 E4','E3 A3 B3 D4'])=>({
 K:['Kick',{kick:D(X4)}],KF:['Kick corte',{kick:D(X4,'x...x...x..x..x.')}],
 H1:['Hats',{oh:D('..x...x...x...x.')}],H2:['Hats 16',{oh:D('..x...x...x...x.'),ch:D('o-o-o-o-o-o-o-o-'),clap:D('....x.......x...')}],H3:['Todo',{oh:D('..x...x...x...x.'),ch:D('oxo-oxo-oxo-oxo-'),clap:D('....x.......x...','....x.......x.xx'),lata:D('...x..x....x....'),tom:D('.......x.....o..')}],
 T:['Percusión',{lata:D('...x..x....x....'),tom:D('.......x.....o..')}],RO:['Redoble',{clap:D('....x.......x... ....x.......x... x...x...x...x... x.x.x.x.xxxxxxxx'),ch:D('oooooooooooooooo')}],
 L:['Ácido',{acid:q('F#2!:1 F#2:1 .:1 F#3:1 F#2:1 .:1 A2:1 F#2:1 .:1 F#2!:1 E3:1 F#2:1 C#3:1 .:1 F#2:1 B2:1',4)}],L2:['Ácido 2',{acid:q('F#2!:1 F#3:1 F#2:1 .:1 G2:1 F#2:1 F#3!:1 .:1 F#2:1 A2:1 .:1 F#2:1 C#3!:2 B2:1 A2:1 F#2!:1 F#3:1 F#2:1 .:1 G2:1 F#2:1 F#3!:1 .:1 E3:2 C#3:1 F#2:1 .:1 G2:1 A2:1 E2:1',2)}],
 S:['Golpes',{stab:ac(A,'...x............',.5)}],S2:['Golpes 2',{stab:ac(A,'...x.....x......',.5)}],M:['Máquina',{maq:q('F#2:32 .:16 E2:16')}],A:['Fondo',{pad:ac(A,'x...............',1)}],U:['Subida',{sube:q('F#3:64')}]}),
a:{Kick:'K K K K K K KF . . K K K K K K',Hats:'T H1 H1 H2 H2 H3 H3 . RO H3 H3 H3 H3 H2 H1','Ácido':'. . . L L L L2 L L2 L2 L L2 L2 . .',Golpes:'. . S S . S2 S2 S S S2 S2 S2 S2 S .',Fondo:'A . . . . . . A A . . . . . A',Efectos:'M . . . M . U M U M . M . . M'},
au:[['acid','LOG',[[12,7.6],[27.9,10.5],[28,8],[35.9,12],[36,10],[51.9,12.6],[52,9]]],['acid','p.res',[[12,6],[36,14]]]]},
/* ------------------------------------------------------------------ */
{n:'Horizonte',g:'Trance',bpm:138,sw:0,d:'Pausa emotiva y gran drop de sierras',
c:{kick:['4:909 clásico','kick',{p:{f:41.2,pa:3.1,d:.28}}],clap:['4:Palma 909','clap'],ch:['4:Cerrado 909','hat'],oh:['4:Abierto 909','oh',{p:{d:.2}}],sn:['4:Potente 909','snare',{fx:[RV(.25)]}],
 bajo:['2:Mamut','bass',{p:{mono:0}}],pluck:['2:Chispa','arp',{fx:[DL(.4),RV(.35,.7)]}],gate:['2:Pulso trance','pad'],super:['2:Gigante','chord',{fx:[RV(.3,.7)]}],lead:['2:Estadio','lead',{fx:[DL(.3),RV(.35,.7)]}],piano:['3:Cine','lead2'],sube:['2:Despegue','fx'],cae:['2:Caída','fx']},
bus:[['Batería',['clap','ch','oh','sn'],[]],['Synths',['pluck','gate','super','lead'],[DK_(.68,.9)]]],fx:{bajo:[DK_(.95,.5,'kick')]},
p:(A=['G3 C4 E4 G4','A3 D4 F#4 A4','B3 E4 G4 B4','B3 D4 G4 B4'],R=['C2','D2','E2','G1'])=>({
 K:['Kick',{kick:D(X4)}],KF:['Kick corte',{kick:D(X4,'x...x...........')}],
 H1:['Hats',{oh:D('..x...x...x...x.')}],H2:['Hats y palmas',{oh:D('..x...x...x...x.'),ch:D('o-o-o-o-o-o-o-o-'),clap:D('....x.......x...')}],
 RO:['Redoble',{sn:D('x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxxxxxxxxxx')}],
 B:['Bajo rodante',{bajo:ba(R,'.xxx.xxx.xxx.xxo',.8)}],P:['Arpegio',{pluck:ar(A,'0.12.30.12.3C.B.',1,12)}],G:['Pulso',{gate:ac(A,'x...............',1)}],
 C:['Sierras',{super:ac(A,'x..x..x..x..x.x.',.85)}],CL:['Sierras largas',{super:ac(A,'x...............',1)}],
 L:['Himno',{lead:q('E5!:6 D5:2 E5:4 G5:4 F#5!:6 E5:2 D5:4 A4:4 B4!:6 E5:2 G5:4 F#5:4 D5:6 B4:2 D5:4 D5:4')}],L2:['Himno alto',{lead:q('G5!:6 E5:2 G5:4 B5:4 A5!:6 G5:2 F#5:4 D5:4 E5!:6 G5:2 B5:4 E6:4 D6:6 B5:2 A5:4 G5:4')}],
 N:['Piano',{piano:q('C3+G3+E4:16 D3+A3+F#4:16 E3+B3+G4:16 G2+D3+B3:16')}],N2:['Piano melodía',{piano:q('C3+E5!:6 D5:2 E5:4 G5:4 D3+F#5!:6 E5:2 D5:4 A4:4 E3+B4!:6 E5:2 G5:4 F#5:4 G2+D5:6 B4:2 D5:8')}],
 S:['Subida',{sube:q('E3:64')}],Z:['Caída',{cae:q('E4:32 .:32')}]}),
a:{Kick:'K K K K K KF . . . K K K K K K',Batería:'H1 H1 H2 H2 H2 H2 . . RO H2 H2 H2 H2 H2 H1',Bajo:'. B B B B B . . . B B B B B .',Arpegio:'. . P P P P P . P . . P P P .',Pulso:'. . . . G G G G G . . . . . G',Sierras:'. . . . . . . CL CL C C C C . .',Himno:'. . . . . . . . L L L2 L L2 . .',Piano:'. . . . . . N N2 . . . . . . N',Efectos:'. . . . . . Z . S Z . . . Z .'},
au:[['pluck','LOG',[[8,8],[23.9,12.5],[24,12.5],[28,9.5],[36,13]]],['super','LOG',[[28,7.5],[35.9,13],[36,13.2]]],['bajo','LOG',[[4,7.5],[20,10.5]]]]},
/* ------------------------------------------------------------------ */
{n:'Doble filo',g:'Drum & bass',bpm:174,sw:.06,d:'Batería rápida, bajo Reese y piano',
c:{kick:['4:909 clásico','kick',{p:{f:52,pa:2.8,d:.2,cl:.6}}],sn:['4:Potente 909','snare',{p:{f:200,nd:.16},fx:[RV(.1,.3)]}],gh:['4:Seca','perc',{pan:.1}],ch:['4:Cerrado 909','hat',{pan:-.1}],oh:['4:Abierto 909','oh',{p:{d:.18}}],sh:['4:Shaker','hat',{pan:.3}],
 reese:['2:Reese oscuro','bass',{fx:[HP(75),['dst',{a:.3,x:.4}]]}],sub:['2:Sub limpio','sub'],pad:['2:Coral','pad'],piano:['3:Cine','lead2',{fx:[RV(.35,.8)]}],lead:['2:Navaja','lead',{fx:[DL(.35),RV(.25)]}],pluck:['2:Cuerda','arp',{fx:[DL(.4),RV(.3)]}],sube:['2:Despegue','fx']},
bus:[['Batería',['kick','sn','gh','ch','oh','sh'],[['cmp',{a:.4,g:1}],['dst',{a:.12,x:.35}]]],['Bajos',['reese','sub'],[DK_(.85,.55,'kick',4)]],['Música',['pad','piano','lead','pluck'],[DK_(.45,.5,'sn',4)]]],fx:{},
p:(A=['Ab3 C4 Eb4 G4','F3 Ab3 C4 Eb4','Eb3 G3 Bb3 C4','G3 Bb3 C4 E4'],R=['F1','Db1','Ab1','C1'])=>({
 R0:['Hats',{ch:D('x.-.x.-.x.-.x.-.'),sh:D('-o-o-o-o-o-o-o-o')}],R1:['Ritmo',{kick:D('x.........x.....'),sn:D('....x.......x...'),ch:D('x.-.x.-.x.-.x.-.'),sh:D('-o-o-o-o-o-o-o-o')}],
 R2:['Ritmo roto',{kick:D('x.........x..... x.x.......x.....','x.x.......xx....'),sn:D('....x.......x...','....x.......x.xx'),gh:D('.......-.-.....- .......-.-....-.'),ch:D('x.-.x.-.x.-.x.-.'),oh:D('......x.........'),sh:D('-o-o-o-o-o-o-o-o')}],
 RO:['Redoble',{sn:D('x.......x....... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxx........')}],
 B:['Reese',{reese:q('F1:10 .:2 F1:2 Ab1:2 Db2:10 .:2 Ab1:2 Db2:2 Ab1:10 .:2 Ab1:2 Bb1:2 C2:8 E2:4 G1:4'),sub:q('F1:12 F1:4 Db2:12 Db2:4 Ab1:12 Ab1:4 C2:12 C2:4')}],
 B2:['Reese roto',{reese:q('F1:3 .:1 F1:2 F2:2 .:2 Eb2:2 C2:2 Ab1:2 Db2:3 .:1 Db2:2 Ab2:2 .:2 F2:2 Eb2:2 Db2:2 Ab1:3 .:1 Ab1:2 Eb2:2 .:2 C2:2 Bb1:2 Ab1:2 C2:3 .:1 C2:2 G2:2 .:2 E2:2 C2:2 G1:2'),sub:q('F1:8 .:2 F1:6 Db2:8 .:2 Db2:6 Ab1:8 .:2 Ab1:6 C2:8 .:2 C2:6')}],
 A:['Coro',{pad:ac(A,'x...............',1)}],N:['Piano',{piano:q('F2+C4:4 G4:4 C5:4 G5:4 Db2+F5:6 Eb5:2 C5:8 Ab2+Eb5:4 C5:4 Bb4:4 C5:4 C2+E5:6 G5:2 C5:8')}],
 G:['Cuerdas',{pluck:ar(['F4 Ab4 C5 Eb5','F4 Ab4 Db5 Eb5','Eb4 Ab4 C5 Eb5','E4 G4 Bb4 C5'],'0..1..2..3..2.1.')}],
 L:['Lead',{lead:q('C5:3 Eb5:3 F5:6 .:4 F5:3 Eb5:3 C5:6 .:4 Eb5:3 F5:3 Ab5:6 .:4 G5:6 E5:6 C5:4')}],S:['Subida',{sube:q('F3:64')}]}),
a:{Batería:'R0 R0 R1 R1 . RO R2 R2 R2 R2 R1 . RO R2 R2 R2 R2 R1 R0',Bajo:'. . . . . . B B2 B B2 . . . B2 B B2 B2 . .',Coro:'A A A A A A . . A A A A A . . A A A A',Piano:'. N N N N . . . . . N N N . . . . N N',Cuerdas:'. . . G G G . . G G . G G G G G G . .',Lead:'. . . . . . . . . . . . . L . L L . .',Efectos:'. . . . . S . . . . . . S . . . . . .'},
au:[['reese','LOG',[[24,8],[31.9,10.5],[32,8.5],[39.9,11.5],[52,8.5],[67.9,12]]],['pad','LOG',[[0,8],[23,12],[24,10]]]]},
/* ------------------------------------------------------------------ */
{n:'Grieta',g:'Dubstep',bpm:140,sw:0,d:'Medio tiempo, gruñidos que responden',
c:{kick:['4:Trap corto','kick',{p:{f:43.65,d:.3}}],sn:['4:Gorda','snare',{p:{f:185},fx:[RV(.22,.4)]}],cl:['4:Apretado','clap'],ch:['4:Trap fino','hat'],oh:['4:Aire','oh'],
 sub:['2:Sub limpio','sub'],garg:['2:Garganta','bass',{fx:[HP(80)]}],wob:['Wobble','bass',{fx:[HP(80),['dst',{a:.35,x:.5}]]}],metal:['2:Metal FM','bass',{fx:[HP(80),RV(.12)]}],tal:['2:Taladro','bass',{fx:[HP(80)]}],
 pad:['2:Vidrio','pad'],caja:['2:Caja de música','lead2',{fx:[DL(.35),RV(.5,.9)]}],lead:['2:Voz de robot','lead',{fx:[DL(.3),RV(.35)]}],sube:['2:Despegue','fx'],laser:['2:Láser doble','fx',{fx:[DL(.4),RV(.4)]}]},
bus:[['Batería',['kick','sn','cl','ch','oh'],[['cmp',{a:.4,g:1}]]],['Bajos',['garg','wob','metal','tal'],[['cmp',{a:.45,g:1}],DK_(.95,.55,'kick',4),DK_(.9,.6,'sn',4)]],['Ambiente',['pad','caja','lead'],[DK_(.5,.8,'sn',8)]]],fx:{sub:[DK_(.9,.5,'kick',4)]},
p:(A=['F3 Ab3 C4 Eb4','F3 Ab3 Db4 F4','Ab3 C4 Eb4 G4','G3 Bb3 C4 E4'])=>({
 R0:['Hats',{ch:D('x...x...x...x.xx'),oh:D('........x.......')}],R1:['Medio tiempo',{kick:D('x............... x..x............ x............... x..x......x.....'),sn:D('........x.......','........x.....x.'),cl:D('........x.......'),ch:D('x.x.x.x.x.x.x.xx')}],
 R2:['Medio tiempo 2',{kick:D('x.....x......... x..x......x.....'),sn:D('........x.......','........x...x.xx'),cl:D('........x.......'),ch:D('x.xxx.x.x.xxx.xx x.x.xxx.x.x.xoxo'),oh:D('............x...')}],
 RO:['Redoble',{sn:D('x.......x....... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxx........')}],
 B1:['Gruñido A',{garg:q('F1!:4 .:4 .:8 Ab1:3 F1:3 .:10 F1!:4 .:4 .:8 C2:2 Ab1:2 F1:2 .:10'),wob:q('.:6 F1:2 .:2 F1:6 .:16 .:6 F1:2 .:2 Ab1:6 .:6 F1:2 .:8'),metal:q('.:16 .:6 C2:1 .:1 .:2 F2:2 C2:2 Eb2:2 .:16 .:10 F2:1 F2:1 Ab2:2 C3:2'),sub:q('F1:6 .:4 F1:6 Ab1:6 .:4 F1:6 F1:6 .:4 Ab1:6 C2:6 .:4 F1:6')}],
 B2:['Gruñido B',{tal:q('F1!:3 F1:3 .:4 F2:2 Eb2:2 C2:2 .:16 Db2!:3 Db2:3 .:4 Db2:2 Eb2:2 Ab1:2 .:16'),garg:q('.:16 Ab1!:4 .:6 Ab1:1 .:1 C2:2 Eb2:2 .:16 C2!:4 .:6 C2:1 .:1 E2:2 G2:2'),metal:q('.:7 F2:1 .:24 .:7 F2:1 .:24'),sub:q('F1:6 .:4 F1:6 Ab1:6 .:4 Ab1:6 Db2:6 .:4 Db2:6 C2:6 .:4 C2:6')}],
 A:['Vidrio',{pad:ac(A,'x...............',1)}],C:['Caja de música',{caja:q('F4:4 C5:4 Ab4:4 Eb4:4 F4:4 Db5:4 C5:8 Eb5:4 C5:4 Ab4:4 Bb4:4 G4:4 E4:4 C5:8')}],
 L:['Voz',{lead:q('F4:6 G4:2 Ab4:8 Ab4:6 F4:2 Db4:8 Eb4:6 F4:2 C5:8 Bb4:6 G4:2 E4:8')}],S:['Subida',{sube:q('F3:64')}],Z:['Láser',{laser:q('.:28 F5:4 .:28 C5:4')}]}),
a:{Batería:'. R0 R0 RO R1 R1 R2 R2 . R0 RO R2 R2 R2 R2 R0',Bajos:'. . . . B1 B2 B1 B2 . . . B2 B1 B2 B1 .',Vidrio:'A A A A . . . . A A A . . . . A','Caja de música':'C C C . . . . . C C . . . . . C',Voz:'. . L L . . . . . L L . . L L .',Efectos:'. . . S . Z . Z . . S . Z . Z .'},
au:[['wob','LOG',[[16,8],[23.9,10],[24,8.5],[44,8.5],[59.9,11.5]]],['pad','LOG',[[0,8],[15.9,13],[32,8.5],[43.9,13]]]]},
/* ------------------------------------------------------------------ */
{n:'Algodón',g:'Future bass',bpm:150,sw:.08,d:'Acordes que respiran con el ducking',
c:{kick:['4:Trap corto','kick',{p:{f:51.9,d:.3}}],sn:['4:Trap','snare',{fx:[RV(.18)]}],cl:['4:Trap clap','clap'],ch:['4:Trap fino','hat',{pan:.1}],oh:['4:Aire','oh'],
 sub:['Sub 808','sub'],super:['2:Gigante','chord',{fx:[RV(.28,.6)]}],acorde:['2:Coral','pad'],lead:['2:Voz de robot','lead',{fx:[DL(.35),RV(.35,.6)]}],camp:['2:Caja de música','arp',{pan:.15,fx:[DL(.4),RV(.4,.8)]}],piano:['3:Pop brillante','lead2',{fx:[RV(.3,.6)]}],sube:['2:Despegue','fx']},
bus:[['Batería',['kick','sn','cl','ch','oh'],[['cmp',{a:.35,g:1}]]],['Acordes',['super','acorde'],[DK_(.92,.9,'',2,.02,1.1)]],['Melodías',['lead','camp','piano'],[DK_(.4,.7,'kick',4)]]],fx:{sub:[DK_(.9,.45,'kick',4)]},
p:(A=['Ab3 C4 Eb4 G4 C5','Bb3 D4 F4 A4 D5','G3 Bb3 D4 F4 Bb4','C4 Eb4 G4 Bb4 D5'],R=['Ab1','Bb1','G1','C2'])=>({
 R0:['Hats',{ch:D('x.-.x.-.x.-.x-x-')}],R1:['Drop',{kick:D('x.....x......... x..x............'),sn:D('........x.......','........x.....xx'),cl:D('........x.......'),ch:D('x.x.x.x.x.x.xxxx x.x.xxx.x.x.x.x.'),oh:D('............x...')}],
 R2:['Estrofa',{kick:D('x.........x.....'),cl:D('........x.......'),ch:D('x.-.x.-.x.-.x.-.')}],RO:['Redoble',{sn:D('x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxxxxxx....'),cl:D('....x.......x...')}],
 C:['Acordes grandes',{super:ac(A,'x.....x...x.....',.95),sub:ba(R,'x.....x...x.....',.9)}],C2:['Acordes cortados',{super:ac(A,'x..x..x...x.x.x.',.8),sub:ba(R,'x..x..x...x.....',.9)}],
 A:['Coro',{acorde:ac(A,'x...............',1)}],N:['Piano',{piano:q('Ab2+C4+Eb4+G4:12 C5:4 Bb2+D4+F4+A4:12 D5:4 G2+Bb3+D4+F4:12 Bb4:4 C3+Eb4+G4+Bb4:16')}],N2:['Piano rítmico',{piano:ac(A,'x..x..x...x.....',.8)}],
 L:['Voz',{lead:q('C5:2 .:1 C5:1 Eb5:2 G5:4 F5:2 Eb5:2 .:2 D5:2 .:1 D5:1 F5:2 A5:4 G5:2 F5:2 .:2 D5:2 .:1 D5:1 F5:2 Bb5:4 A5:2 F5:2 .:2 G5:3 F5:3 Eb5:2 D5:4 C5:4')}],L2:['Voz cortada',{lead:q('G5:1 .:1 G5:1 Eb5:1 .:1 C5:1 Eb5:2 G5:3 F5:3 Eb5:2 F5:1 .:1 F5:1 D5:1 .:1 Bb4:1 D5:2 F5:3 A5:3 F5:2 D5:1 .:1 D5:1 F5:1 .:1 Bb5:1 A5:2 F5:3 D5:3 Bb4:2 C5:1 .:1 Eb5:1 G5:1 .:1 Bb5:1 G5:2 F5:4 D5:4')}],
 G:['Campanas',{camp:ar(['C5 Eb5 G5 Bb5','D5 F5 A5 C6','D5 F5 Bb5 C6','Eb5 G5 Bb5 D6'],'0..1..2...3...1.')}],S:['Subida',{sube:q('C4:64')}]}),
a:{Batería:'. R0 R2 R2 RO R1 R1 R1 R1 . R2 RO R1 R1 R1 R1 .',Drop:'. . . . . C C2 C C2 . . . C2 C C2 C2 .',Coro:'A A A A A . . . . A A A . . . . A',Piano:'N N N N2 N2 . . . . N N2 N2 . . . . N',Voz:'. . . L . . . L L2 . L . L2 L L2 L .',Campanas:'. G G . . G G . . G . . G G G G G',Efectos:'. . . . S . . . . . . S . . . . .'},
au:[['acorde','LOG',[[0,8],[19.9,13],[36,8.5],[47.9,13]]]]},
/* ------------------------------------------------------------------ */
{n:'Neón 88',g:'Synthwave',bpm:104,sw:0,d:'Bajo de arpegio y caja con mucho eco',
c:{kick:['4:909 clásico','kick',{p:{f:49,d:.26,pa:2}}],sn:['4:Ochentera','snare'],ch:['4:Cerrado 909','hat'],oh:['4:Abierto 909','oh',{p:{d:.3}}],tom:['4:Lo-fi','perc',{p:{f:110,pa:1.2,pd:.08,d:.4,cl:.35},pan:-.2,fx:[RV(.35,.6)]}],
 bajo:['Bajo','bass',{fx:[['cho',{a:.15,v:.5}]]}],pad:['2:Aurora','pad',{fx:[['cho',{a:.4,v:.4}]]}],arp:['Pluck','arp',{fx:[DL(.35),RV(.3)]}],lead:['2:Navaja','lead',{fx:[DL(.32),RV(.35,.7)]}],teclas:['2:Piano FM','chord',{fx:[['cho',{a:.35,v:.6}],RV(.25)]}]},
bus:[['Batería',['kick','sn','ch','oh','tom'],[['cmp',{a:.35,g:1}]]],['Synths',['pad','arp','teclas','lead'],[DK_(.4,.8,'kick',4,0,.8)]]],fx:{bajo:[DK_(.7,.4,'kick',4)]},
p:(A=['D4 F4 A4 C5','D4 F4 Bb4 D5','C4 F4 A4 C5','C4 E4 G4 C5'],R=['D2','Bb1','F1','C2'])=>({
 R0:['Kick y hats',{kick:D(X4),ch:D('x.o.x.o.x.o.x.o.')}],R1:['Ritmo',{kick:D('x.......x.x.....'),sn:D('....x.......x...'),ch:D('x.o.x.o.x.o.x.o.'),oh:D('..............x.')}],R2:['Ritmo con toms',{kick:D('x.......x.x.....'),sn:D('....x.......x...'),ch:D('xoo.xoo.xoo.xoo.'),oh:D('..............x.'),tom:[...D('................','..........x.xx..')].map((n,i)=>({...n,n:[67,62,57][i]}))}],
 B:['Bajo octavas',{bajo:ba(R,'x.xox.xox.xox.xo',.75)}],B0:['Bajo largo',{bajo:ba(R,'x.......x.......',.95)}],A:['Colchón',{pad:ac(A,'x...............',1)}],
 G:['Arpegio',{arp:ar(A,'0123210123AB3210')}],T:['Teclas',{teclas:ac(A,'x.....x.....x...',.8)}],
 L:['Lead',{lead:q('A4:6 D5:2 F5:4 E5:4 D5:8 Bb4:4 D5:4 C5:6 F5:2 A5:4 G5:4 E5:10 D5:2 C5:4')}],L2:['Lead 2',{lead:q('F5:3 E5:3 D5:2 A5:8 F5:3 D5:3 Bb4:2 D5:8 A5:3 G5:3 F5:2 C6:8 Bb5:3 A5:3 G5:2 E5:8')}]}),
a:{Batería:'. R0 R1 R1 R2 R1 R2 . R0 R2 R1 R2 R1 .',Bajo:'B0 B0 B B B B B B0 B B B B B B0','Colchón':'A A A A A A A A A A A A A A',Arpegio:'. G G . . G G G G G G G G .',Teclas:'. . . T T T T T . T T T T T',Lead:'. . . . L L L2 . . L L2 L L2 .'},
au:[['arp','LOG',[[4,8],[12,12],[28,8.5],[36,12.5]]],['pad','LOG',[[0,8.5],[8,11],[28,9],[36,12]]]]},
/* ------------------------------------------------------------------ */
{n:'Malecón',g:'Moombahton',bpm:108,sw:.05,d:'Dembow electrónico con pluck tropical',
c:{kick:['4:Dembow','kick',{p:{f:49}}],sn:['4:Reggaetón','snare'],clap:['4:Apretado','clap'],ch:['4:Cerrado 808','hat'],sh:['4:Shaker','hat',{pan:.25}],rim:['4:Rim','perc',{pan:-.3,fx:[DL(.2)]}],
 bajo:['2:Mamut','bass'],mad:['2:Madera','lead',{fx:[DL(.28),RV(.25)]}],fest:['2:Festival','chord',{fx:[RV(.25)]}],pad:['2:Coral','pad'],silb:['Silbido','lead2',{fx:[DL(.35),RV(.4)]}],sube:['2:Despegue','fx']},
bus:[['Batería',['sn','clap','ch','sh','rim'],[['cmp',{a:.35,g:1}]]],['Música',['mad','fest','pad','silb'],[DK_(.6,.7,'kick',4)]]],fx:{bajo:[DK_(.9,.6,'kick',4)]},
p:(A=['G3 Bb3 D4 G4','G3 Bb3 Eb4 G4','F3 A3 C4 F4','F#3 A3 D4 F#4'],R=['G1','Eb1','F1','D1'])=>({
 K:['Kick',{kick:D(X4)}],H1:['Dembow',{sn:D('...x..x....x..x.'),ch:D('x.-.x.-.x.-.x.-.')}],H2:['Dembow lleno',{sn:D('...x..x....x..x.','...x..x....x.xxx'),clap:D('......x.......x.'),ch:D('x.-.x.-.x.-.x.-.'),sh:D('-o-o-o-o-o-o-o-o'),rim:D('x.....o..o......')}],
 H0:['Percusión',{rim:D('x..x..x...x..x..'),sh:D('-o-o-o-o-o-o-o-o')}],RO:['Redoble',{sn:D('x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxx........')}],
 B:['Bajo',{bajo:ba(R,'x..x..x.x..x..o.',.8)}],M:['Madera',{mad:q('G4:3 Bb4:3 D5:2 .:2 C5:2 Bb4:2 A4:2 G4:3 Bb4:3 Eb5:2 .:2 D5:2 Bb4:4 A4:3 C5:3 F5:2 .:2 Eb5:2 C5:2 A4:2 F#4:3 A4:3 D5:2 .:2 C5:2 A4:4')}],M2:['Madera 2',{mad:q('D5:1 .:1 D5:1 Bb4:3 G4:2 D5:3 C5:3 Bb4:2 Eb5:1 .:1 Eb5:1 Bb4:3 G4:2 Eb5:3 D5:3 Bb4:2 C5:1 .:1 C5:1 A4:3 F4:2 F5:3 Eb5:3 C5:2 D5:1 .:1 D5:1 A4:3 F#4:2 C5:3 A4:3 F#4:2')}],
 C:['Golpes',{fest:ac(A,'...x..x....x..x.',.6,12)}],A:['Coro',{pad:ac(A,'x...............',1)}],W:['Silbido',{silb:q('D5:8 G5:6 F5:2 Eb5:12 D5:4 C5:8 F5:6 Eb5:2 D5:16')}],S:['Subida',{sube:q('G3:64')}]}),
a:{Kick:'K K K K . . K K K K . . K K K K K',Batería:'H0 H1 H1 H2 . RO H2 H2 H2 H2 H0 RO H2 H2 H2 H2 H0',Bajo:'. . B B . . B B B B . . B B B B .',Madera:'M M M M2 M M2 M2 M M2 M . M2 M2 M M2 M M',Golpes:'. . . . . . C C C C . . C C C C .',Coro:'. A A A A A . . A A A A . . A A A',Silbido:'. . . . W W . . . . W W . W . W .',Efectos:'. . . . . S . . . . . S . . . . .'},
au:[['mad','LOG',[[0,8.5],[12,12.5],[16,9],[23.9,13]]]]},
/* ------------------------------------------------------------------ */
{n:'Martillo',g:'Hardstyle',bpm:150,sw:0,d:'Kick saturado afinado y melodía épica',
c:{kick:['4:Hardstyle','kick',{p:{f:49,d:.42}}],clap:['4:Palma 909','clap'],sn:['4:Potente 909','snare',{fx:[RV(.2)]}],oh:['4:Abierto 909','oh',{p:{d:.18}}],ch:['4:Cerrado 909','hat'],
 bajo:['2:Taladro','bass',{fx:[HP(60)]}],super:['2:Gigante','chord',{fx:[RV(.3,.6)]}],lead:['2:Estadio','lead',{fx:[['dst',{a:.2,x:.3}],DL(.25),RV(.35,.7)]}],piano:['3:Cine','lead2',{fx:[RV(.35,.8)]}],pad:['2:Aurora','pad'],sube:['2:Despegue','fx'],cae:['2:Caída','fx']},
bus:[['Batería',['clap','sn','oh','ch'],[]],['Synths',['super','lead','pad'],[DK_(.72,.85,'kick',4,.08,1.2)]]],fx:{bajo:[DK_(1,.5,'kick',4,.4,1)]},
p:(A=['G3 Bb3 Eb4 G4','A3 C4 F4 A4','Bb3 D4 G4 Bb4','A3 D4 F#4 A4'],R=['Eb2','F2','G2','D2'],kt=[-4,-2,0,-5])=>({
 K:['Kick',{kick:D(X4,'x...x...x...x.x.')}],KT:['Kick afinado',{kick:D(X4).map(n=>({...n,n:60+kt[n.s>>4]}))}],KR:['Kick redoble',{kick:D('x...............','x...x...xxx.xxxx')}],
 H1:['Hats',{oh:D('..x...x...x...x.')}],H2:['Hats y palmas',{oh:D('..x...x...x...x.'),clap:D('....x.......x...'),ch:D('o-o-o-o-o-o-o-o-')}],RO:['Redoble',{sn:D('x...x...x...x... x...x...x...x... x.x.x.x.x.x.x.x. xxxxxxxxxxxx....')}],
 B:['Bajo inverso',{bajo:ba(R,'..x...x...x...x.',1)}],B0:['Bajo en Sol',{bajo:ba(['G2','G2','G2','G2'],'..x...x...x...x.',1)}],C:['Sierras',{super:ac(A,'x.....x.....x...',.95)}],CL:['Sierras largas',{super:ac(A,'x...............',1)}],
 L:['Himno',{lead:q('G5!:4 Bb5:4 Eb5:4 G5:4 F5!:4 A5:4 C5:4 F5:4 D5!:4 G5:4 Bb5:4 A5:2 G5:2 F#5!:6 A5:2 D5:4 F#5:4')}],L2:['Himno alto',{lead:q('Bb5!:3 A5:3 G5:2 Eb5:4 G5:4 C6!:3 Bb5:3 A5:2 F5:4 A5:4 D6!:3 C6:3 Bb5:2 G5:4 Bb5:4 A5!:6 G5:2 F#5:4 D5:4')}],
 N:['Piano',{piano:q('Eb2+G4:4 Bb4:4 Eb4:4 G4:4 F2+F4:4 A4:4 C4:4 F4:4 G2+D4:4 G4:4 Bb4:4 A4:2 G4:2 D2+F#4:6 A4:2 D4:8')}],A:['Colchón',{pad:ac(A,'x...............',1)}],S:['Subida',{sube:q('G3:64')}],Z:['Caída',{cae:q('G4:32 .:32')}]}),
a:{Kick:'K K K KR . . KR KT KT KT KT . KR KT KT KT KT K',Batería:'. H1 H2 H2 . . RO H2 H2 H2 H2 . RO H2 H2 H2 H2 H1',Bajo:'. B0 B0 B0 . . . B B B B . . B B B B B0',Sierras:'. . . . . CL CL C C C C CL CL C C C C .',Himno:'. . . . . . L L L2 L L2 . L L2 L L2 L .',Piano:'. . . . N N . . . . . N . . . . . N','Colchón':'A . . . A A A . . . . A A . . . . A',Efectos:'. . . S Z . S . . . . Z S . . . . Z'},
au:[['super','LOG',[[20,8],[27.9,13],[28,13],[44,8.5],[51.9,13.2]]]]},
/* ------------------------------------------------------------------ */
{n:'Colmillo',v:4,g:'Dubstep',bpm:140,sw:0,d:'Un gruñido que habla y otro que le contesta',m:[['clp',{t:-4,g:6,k:.25,o:1}],['lim',{g:12.5,c:-1,r:.08,st:1}]],
c:{kick:['4:Kick dubstep','kick',{p:{f:43.65}}],sn:['4:Snare dubstep','snare'],cl:['4:Clap dubstep','clap'],ch:['4:Hat dubstep','hat',{pan:.1}],cr:['4:Crash dubstep','oh'],
 sub:['2:Sub limpio','sub'],yoi:['5:Yoi yoi','bass',{p:{m1:0},fx:[HP(100)]}],gru:['5:Gruñido','bass',{p:{m1:0},fx:[HP(100),['ott',{d:.5}]]}],moto:['5:Motosierra','bass',{fx:[HP(100)]}],chi:['5:Chillido','bass',{fx:[HP(150),RV(.12,.3)]}],
 pad:['5:Aurora boreal','pad'],caja:['5:Gota de vidrio','lead2'],lead:['5:Láser vocal','lead'],sube:['2:Despegue','fx']},
bus:[['Batería',['kick','sn','cl','ch'],[['clp',{t:-5,g:2,k:.3,o:1.5}]]],['Bajos',['yoi','gru','moto','chi'],[['cpx',{t:-16,r:4,k:6,a:.008,l:.08,g:3.5}],DK_(1,.5,'kick',4,.04,1),DK_(1,.65,'sn',4,.06,1)]],['Ambiente',['pad','caja','lead'],[DK_(.5,.8,'sn',8)]]],fx:{sub:[DK_(1,.45,'kick',4,.04,1),DK_(.9,.6,'sn',4,.06,1)]},
p:(A=['F3 Ab3 C4 Eb4','Db3 F3 Ab3 C4','Ab3 C4 Eb4 G4','C3 E3 G3 Bb3'],R=['F1','F1','F1','Ab1'],Q=['F1','F1','Db1','C1'],
 Y='x_____..........',a1='x_____....x_____ x_____....x_x_x_ x_____....x_____ x___x___........',a2='................')=>({
 R0:['Hats',{ch:D('x...x...x...x.xx'),cr:D(CR)}],
 R1:['Medio tiempo',{kick:D('x............... x...........x... x.....x......... x.....x...x.....'),sn:D('........x.......'),cl:D('........x.......'),ch:D('..x...x...x...x.'),cr:D(CR)}],
 R2:['Medio tiempo 2',{kick:D('x.....x......... x...........x... x.....x...x..... x...x...........'),sn:D('........x.......','........x...x.xx'),cl:D('........x.......'),ch:D('x.x.x.x.x.x.x.x.'),cr:D(CR)}],
 RO:['Subida de batería',{kick:UK(),sn:UPS,chi:q('.:58 F2:5 .:1')}],
 B1:['Pregunta y respuesta',{yoi:b4(R,'x_________...... x_________...... x_________...... x___x_____......'),gru:b4(R,'..........x_____ ..........x_o_x_ ..........x_____ ................'),moto:b4(R,'................ ................ ................ ..........x.x.x.'),sub:b4(R,'x_________x_____ x_________x_x_x_ x_________x_____ x___x_____x.x.x.')}],
 B2:['Respuesta en tresillos',{yoi:b4(R,'x________....... x_________...... x________....... ................'),moto:[...b3(R,'.......xxxx. ............ .......xxxx. ............')],gru:b4(R,'................ ..........x_____ ................ x_____..........'),chi:b4(R,'................ ................ ................ ..........o_o_o_'),sub:[...b4(R,'x_____.......... x_____....x_____ x_____.......... x_____....x_x_x_'),...b3(R,'.......xxxx. ............ .......xxxx. ............')]}],
 B3:['Cambio de sonido',{moto:b4(Q,'x_x_x_____...... x_x_x_____...... x_x_x_____...... x_x_x_____......'),yoi:b4(Q,'..........x_____ ..........x_____ ..........x_____ ................'),chi:b4(Q,'................ ................ ................ ..........o___o_'),sub:b4(Q,'x_x_x_____x_____ x_x_x_____x_____ x_x_x_____x_____ x_x_x_____x___x_')}],
 A:['Fondo',{pad:ac(A,'x...............',1)}],AC:['Fondo con corte',{pad:cut(ac(A,'x...............',1))}],C:['Gotas',{caja:q('F4:4 C5:4 Ab4:4 Eb4:4 Db4:4 Ab4:4 F4:8 Eb4:4 C5:4 Ab4:4 G4:4 E4:4 G4:4 Bb4:8')}],
 L:['Voz',{lead:q('F4:6 G4:2 Ab4:8 Ab4:6 F4:2 Db4:8 Eb4:6 F4:2 C5:8 Bb4:6 G4:2 E4:8')}],LC:['Voz con corte',{lead:cut(q('F4:6 G4:2 Ab4:8 Ab4:6 F4:2 Db4:8 Eb4:6 F4:2 C5:8 Bb4:6 G4:2 E4:8'))}],S:['Subida',{sube:q('F3:56 .:8')}]}),
a:{Batería:'. R0 R0 RO R1 R2 R1 R2 . R0 RO R1 R2 R1 R2 R0',Bajos:'. . . . B1 B2 B1 B3 . . . B2 B3 B2 B3 .',Fondo:'A A A AC . . . . A A AC . . . . A',Gotas:'C C C . . . . . C C . . . . . C',Voz:'. . L LC . . . . . L LC . . . . .',Efectos:'. . . S . . . . . . S . . . . .'},
au:[['*','fx.lim.g',[[0,11.5],[11.9,11.5],[12,9.0],[15.9,9.0],[16,12.5],[31.9,12.5],[32,11.5],[39.9,11.5],[40,9.0],[43.9,9.0],[44,12.5]]],['pad','LOG',[[0,8],[15.4,13],[32,8.5],[43.4,13]]],['yoi','p.fv',[[16,.3],[31.9,.5],[44,.3],[59.9,.7]]]]},
/* ------------------------------------------------------------------ */
{n:'Engranaje',v:4,g:'Riddim',bpm:145,sw:0,d:'Un solo bajo en tresillos, repetido y con silencios',m:[['clp',{t:-4,g:7,k:.15,o:1}],['lim',{g:13,c:-1,r:.06,st:2}]],
c:{kick:['4:Kick riddim','kick',{p:{f:46.25}}],sn:['4:Snare riddim','snare'],cl:['4:Clap riddim','clap'],ch:['4:Hat riddim','hat'],cr:['4:Crash dubstep','oh'],
 sub:['2:Sub limpio','sub'],rid:['5:Riddim seco','bass',{fx:[HP(100)]}],mar:['5:Martillazo','bass',{fx:[HP(100)]}],yoi:['5:Yoi yoi','bass',{fx:[HP(120),RV(.1,.3)]}],
 pad:['5:Niebla cálida','pad'],camp:['5:Chispa digital','arp'],sube:['5:Subida de tabla','fx']},
bus:[['Batería',['kick','sn','cl','ch'],[['clp',{t:-5,g:3,k:.15,o:1.5}]]],['Bajos',['rid','mar','yoi'],[['clp',{t:-7,g:4,k:.4,o:3}],DK_(1,.5,'kick',4,.04,1),DK_(1,.65,'sn',4,.06,1)]]],fx:{sub:[DK_(1,.45,'kick',4,.04,1),DK_(.9,.6,'sn',4,.06,1)]},
p:(F=['F#1','F#1','F#1','F#1'],A=['F#3 A3 C#4','F#3 A3 C#4','D3 F#3 A3','C#3 F3 G#3'],
 u1='x_xx_x__x_x_ x_xx_x__.... x_xx_x__x_x_ x_x_x___....',m1='............ ........xxx. ............ .........xxx',
 u2='x_x_x___xxxx x_x_x___.... x_x_x___xxxx xxx.x___....',m2='............ ........o_x_ ............ ........o.xx')=>({
 R0:['Hats',{ch:D3('x.xx.xx.xx.x'),cr:D(CR)}],
 R1:['Ritmo',{kick:D3('x........... x.........x. x........... x....x....x.'),sn:D3('......x.....'),cl:D3('......x.....'),ch:D3('x.xx.xx.xx.x'),cr:D(CR)}],
 R2:['Ritmo con relleno',{kick:D3('x.........x. x....x....x. x.........x. x..x........'),sn:D3('......x..... ......x..... ......x..... ......x..xxx'),cl:D3('......x.....'),ch:D3('x.xx.xx.xx.x'),cr:D(CR)}],
 RO:['Subida de batería',{kick:UK(),sn:UPS,yoi:q('.:58 F#2:5 .:1')}],
 B1:['Riddim A',{rid:b3(F,u1),mar:b3(F,m1),sub:[...b3(F,u1),...b3(F,m1)]}],
 B2:['Riddim B',{rid:b3(F,u2),mar:b3(F,m2),sub:[...b3(F,u2),...b3(F,m2.replace(/o/g,'x'))]}],
 B3:['Riddim A con respuesta',{rid:b3(F,'x_xx_x__.... x_xx_x__x_x_ x_xx_x__.... x_x_x___....'),yoi:b3(F,'........x___ ............ ........x___ ............'),mar:b3(F,'............ ............ ............ ........sxx.'),sub:b3(F,'x_xx_x__x___ x_xx_x__x_x_ x_xx_x__x___ x_x_x___xxx.')}],
 B0:['Aviso',{rid:b3(F,'x_xx_x...... ............ x_xx_x...... ............')}],
 A:['Niebla',{pad:ac(A,'x...............',1)}],AC:['Niebla con corte',{pad:cut(ac(A,'x...............',1))}],C:['Chispas',{camp:ar(A,'0..1..2...1..A..')}],S:['Subida',{sube:q('F#3:56 .:8')}]}),
a:{Batería:'. . R0 RO R1 R2 R1 R2 . R0 RO R1 R2 R1 R2 .',Bajos:'. . B0 . B1 B1 B1 B2 . B0 . B1 B3 B1 B2 .',Niebla:'A A A AC . . . . A A AC . . . . A',Chispas:'. C C . . . . . C C . . . . . C',Efectos:'. . . S . . . . . . S . . . . .'},
au:[['*','fx.lim.g',[[0,12],[11.9,12],[12,9.5],[15.9,9.5],[16,13],[31.9,13],[32,12],[39.9,12],[40,9.5],[43.9,9.5],[44,13]]],['pad','LOG',[[0,8],[15.4,12.5],[32,8],[43.4,12.5]]],['rid','LOG',[[16,7.7],[31.9,8.3],[44,7.7],[59.9,8.8]]]]},
/* ------------------------------------------------------------------ */
{n:'Avispero',v:4,g:'Riddim',bpm:150,sw:0,d:'Más rápido y sucio: metal en tresillos y alarma',m:[['clp',{t:-5,g:7,k:.1,o:1}],['lim',{g:13.5,c:-1,r:.05,st:2}]],
c:{kick:['4:Kick tearout','kick',{p:{f:41.2}}],sn:['4:Snare metálica','snare',{p:{f:250,nd:.2}}],cl:['4:Clap riddim','clap'],ch:['4:Hat riddim','hat',{pan:-.1}],cr:['4:Crash dubstep','oh'],
 sub:['2:Sub limpio','sub'],mar:['5:Martillazo','bass',{p:{m1:0},fx:[HP(100)]}],moto:['5:Motosierra','bass',{p:{l1:2.6667,m1:0},fx:[HP(100)]}],chi:['5:Chillido','bass',{fx:[HP(150),RV(.1,.3)]}],
 alarma:['5:Alarma','lead2',{fx:[RV(.3)]}],pad:['5:Turbina','pad'],sube:['2:Despegue','fx']},
bus:[['Batería',['kick','sn','cl','ch'],[['clp',{t:-6,g:3,k:.1,o:2}]]],['Bajos',['mar','moto','chi'],[['clp',{t:-8,g:5,k:.3,o:3.5}],DK_(1,.5,'kick',4,.04,1),DK_(1,.65,'sn',4,.06,1)]]],fx:{sub:[DK_(1,.45,'kick',4,.04,1),DK_(.9,.6,'sn',4,.06,1)]},
p:(E=['E1','E1','E1','E1'],G=['E1','E1','G1','F1'],A=['E3 G3 B3','E3 G3 B3','G3 B3 D4','F3 A3 C4'],
 u='xxx.xx__xxx. xxx.xx__.... xxx.xx__xxx. xx.xx___....',v='............ ........x___ ............ ............',
 w='x___xx__x___ x___xx__.... x___xx__x___ x_x_x___....',y='............ ........xxxx ............ ........xx.x')=>({
 R0:['Hats',{ch:D3('x.xx.xx.xx.x'),cr:D(CR)}],
 R1:['Ritmo',{kick:D3('x.........x. x....x....x. x.........x. x....x......'),sn:D3('......x.....'),cl:D3('......x.....'),ch:D3('xoxxoxxoxxox'),cr:D(CR)}],
 R2:['Ritmo con relleno',{kick:D3('x..x......x. x....x....x. x..x......x. xx.xx.......'),sn:D3('......x..... ......x..... ......x..... ......x.xxxx'),cl:D3('......x.....'),ch:D3('xoxxoxxoxxox'),cr:D(CR)}],
 RO:['Subida de batería',{kick:UK(),sn:UPS,chi:q('.:58 E2:5 .:1')}],
 B1:['Enjambre A',{mar:b3(E,u),moto:b3(E,v),chi:b3(E,'............ ............ ............ ........oooo'),sub:[...b3(E,u),...b3(E,v),...b3(E,'............ ............ ............ ........xxxx')]}],
 B2:['Enjambre B',{moto:b3(G,w),mar:b3(G,y),sub:[...b3(G,w),...b3(G,y)]}],
 B3:['Enjambre A con cambio',{mar:b3(E,u.slice(0,39)+'xxx......'),chi:b3(E,'............ ........o_o_ ............ ............'),moto:b3(E,'............ ............ ............ ........s_x_'),sub:[...b3(E,u.slice(0,39)+'xxx......'),...b3(E,'............ ........x_x_ ............ ........s_x_')]}],
 AL:['Alarma',{alarma:q('E4:8 .:8 E4:8 .:8 G4:8 .:8 F4:8 .:8')}],A:['Turbina',{pad:ac(A,'x...............',1)}],AC:['Turbina con corte',{pad:cut(ac(A,'x...............',1))}],S:['Subida',{sube:q('E3:56 .:8')}]}),
a:{Batería:'. R0 R0 RO R1 R2 R1 R2 . R0 RO R1 R2 R1 R2 .',Bajos:'. . . . B1 B1 B3 B2 . . . B3 B2 B1 B2 .',Alarma:'AL AL AL AL . . . . AL AL AL . . . . AL',Turbina:'A A A AC . . . . A A AC . . . . A',Efectos:'. . . S . . . . . . S . . . . .'},
au:[['*','fx.lim.g',[[0,12.5],[11.9,12.5],[12,10.0],[15.9,10.0],[16,13.5],[31.9,13.5],[32,12.5],[39.9,12.5],[40,10.0],[43.9,10.0],[44,13.5]]],['pad','LOG',[[0,7.5],[15.4,12.5],[32,8],[43.4,12.5]]],['mar','LOG',[[16,8.6],[31.9,9.2],[44,8.6],[59.9,9.8]]]]},
/* ------------------------------------------------------------------ */
{n:'Cielo roto',v:3,g:'Dubstep melódico',bpm:150,sw:0,d:'Piano, sierras enormes y un gruñido que responde',m:[['clp',{t:-3,g:4,k:.5,o:1}],['lim',{g:9,c:-1,r:.12,st:0}]],
c:{kick:['4:Kick dubstep','kick',{p:{f:49,d:.26}}],sn:['4:Snare cañón','snare'],cl:['4:Clap dubstep','clap'],ch:['4:Hat dubstep','hat'],cr:['4:Crash dubstep','oh'],
 sub:['2:Sub limpio','sub'],super:['5:Súper onda','chord'],yoi:['5:Yoi yoi','bass',{fx:[HP(110)]}],lead:['5:Láser vocal','lead'],piano:['3:Cine','lead2',{fx:[RV(.35,.8)]}],pluck:['5:Pluck de tabla','arp'],pad:['5:Marea alta','pad'],sube:['5:Subida de tabla','fx']},
bus:[['Batería',['kick','sn','cl','ch'],[['clp',{t:-4,g:2,k:.4,o:1}]]],['Acordes',['super','pad'],[DK_(.95,.6,'kick',4),DK_(.85,.6,'sn',4)]],['Melodías',['lead','pluck'],[DK_(.5,.5,'sn',4)]]],fx:{sub:[DK_(1,.5,'kick',4)],yoi:[DK_(1,.5,'sn',4)]},
p:(A=['Bb3 D4 F4 A4','C4 E4 G4 Bb4','D4 F4 A4 C5','A3 C4 E4 G4'],R=['Bb1','C2','D2','A1'],
 st=(x,o)=>o.flatMap(n=>A[n.s/16|0].split(' ').map(k=>({...n,n:mn(k),v:x}))))=>({
 R0:['Hats',{ch:D('x...x...x...x...'),cr:D(CR)}],
 R1:['Medio tiempo',{kick:D('x............... x.........x.....'),sn:D('........x.......'),cl:D('........x.......'),ch:D('..x...x...x...x.'),cr:D(CR)}],
 R2:['Medio tiempo 2',{kick:D('x.....x......... x.........x..... x.....x......... x.........x.....'),sn:D('........x.......','........x...x.xx'),cl:D('........x.......'),ch:D('x.x.x.x.x.x.x.x.'),cr:D('x...............................x...............................')}],
 RO:['Subida de batería',{kick:UK(),sn:UPS}],
 C1:['Sierras largas',{super:ac(A,'x.......x.......',.97),sub:ba(R,'x.......x.......',.97)}],
 C2:['Sierras y respuesta',{super:[...st(.75,b4(R,'x_______x_______ x_______........ x_______x_______ ................')),...st(.8,b3(R,'............ ............ ............ x_x_x_......'))],sub:[...b4(R,'x_______x_______ x_______........ x_______x_______ ................'),...b3(R,'............ ........x_x_ ............ x_x_x_..xxx.')],yoi:b3(R,'............ ........x_x_ ............ ........xxx.')}],
 P:['Piano',{piano:q('Bb2+D4:4 F4:4 A4:8 C3+E4:4 G4:4 C5:8 D3+F4:4 A4:4 D5:6 C5:2 A2+E4:4 A4:4 G4:8')}],P2:['Piano 2',{piano:q('Bb2+A4:6 F4:2 D5:8 C3+G4:6 E4:2 C5:8 D3+A4:6 F4:2 E5:4 D5:4 A2+C5:6 A4:2 E4:8')}],
 PC:['Piano con corte',{piano:cut(q('Bb2+A4:6 F4:2 D5:8 C3+G4:6 E4:2 C5:8 D3+A4:6 F4:2 E5:4 D5:4 A2+C5:6 A4:2 E4:8'))}],
 L:['Himno',{lead:q('D5!:6 F5:2 A5:8 G5!:6 E5:2 C5:8 F5!:6 G5:2 A5:4 C6:4 G5!:6 E5:2 A4:8')}],L2:['Himno alto',{lead:q('A5!:3 F5:3 D5:2 A5:4 Bb5:4 G5!:3 E5:3 C5:2 G5:4 C6:4 A5!:3 F5:3 D5:2 E6:4 D6:4 C6!:6 A5:2 E5:4 G5:4')}],
 G:['Arpegio',{pluck:ar(A,'0.1.2.3.2.1.0.2.')}],GC:['Arpegio con corte',{pluck:cut(ar(A,'0.1.2.3.2.1.0.2.'))}],A:['Marea',{pad:ac(A,'x...............',1)}],AC:['Marea con corte',{pad:cut(ac(A,'x...............',1))}],S:['Subida',{sube:q('D3:56 .:8')}]}),
a:{Batería:'. . R0 RO R1 R1 R2 R2 . R0 RO R2 R2 R2 R2 .',Sierras:'. . . . C1 C2 C1 C2 . . . C1 C2 C1 C2 .',Piano:'P P P2 PC . . . . P P2 . . . . . P',Himno:'. . . . L L L L2 . . . L L2 L L2 .',Arpegio:'. G G GC . . . . G G GC G . G . G',Marea:'A A A AC . . . . A A AC . . . . A',Efectos:'. . . S . . . . . . S . . . . .'},
au:[['*','fx.lim.g',[[0,8],[11.9,8],[12,5.5],[15.9,5.5],[16,9],[31.9,9],[32,8],[39.9,8],[40,5.5],[43.9,5.5],[44,9]]],['pad','LOG',[[0,8.5],[15.4,13],[32,9],[43.4,13]]],['pluck','LOG',[[4,8.5],[15.4,12.5],[36,9],[43.4,13]]]]},
/* ------------------------------------------------------------------ */
{n:'Abismo',v:2,g:'Dubstep profundo',bpm:140,sw:.12,d:'Manda el sub: eco, espacio y wubs en tresillos',m:[['lim',{g:7.5,c:-1,r:.2,st:0}]],
c:{kick:['4:Kick hondo','kick',{p:{f:49}}],sn:['4:Snare dubstep','snare',{p:{f:180,nd:.2,dr:.3},fx:[RV(.3,.7),DL(.12)]}],ch:['4:Hat dubstep','hat',{pan:-.15,p:{d:.035}}],sh:['4:Shaker','hat',{pan:.25}],rim:['4:Rim','perc',{pan:.35,fx:[DL(.45,3,.55),RV(.35,.7)]}],tom:['4:Lo-fi','perc',{pan:-.3,p:{f:88,d:.2},fx:[DL(.3,3,.5)]}],
 sub:['2:Sub limpio','sub'],wub:['5:Wub redondo','bass',{p:{l1:2.6667,m1:0},fx:[HP(60)]}],stab:['5:Pluck de tabla','chord',{fx:[DL(.5,3,.55),RV(.45,.8)]}],pad:['5:Niebla cálida','pad'],flauta:['5:Flauta rara','lead',{fx:[DL(.35,3,.5),RV(.5,.9)]}],agua:['5:Lluvia de datos','fxl',{fx:[RV(.5,.9)]}]},
bus:[['Batería',['kick','sn','ch','sh','tom'],[['cmp',{a:.25,g:1}]]],['Fondo',['stab','pad','flauta'],[DK_(.55,.8,'kick',4)]]],fx:{sub:[DK_(.8,.5,'kick',4)],wub:[DK_(.9,.5,'kick',4)]},
p:(A=['G3 Bb3 D4 F4','G3 Bb3 D4 F4','Eb3 G3 Bb3 D4','F3 A3 C4 E4'],R=['G1','G1','Eb1','F1'],
 w1='x_____...... ............ x_____...... ........x_x_',s1='x_____..x___ ............ x_____..x___ ............',
 w2='x_x_x_...... ........x_x_ x_x_x_...... ........xxx_',s2='x_x_x_..x___ ........x_x_ x_x_x_..x___ ........xxx_')=>({
 R0:['Percusión',{rim:D('...x......x.....'),sh:D('-.o.-.o.-.o.-.o.')}],R1:['Ritmo',{kick:D('x............... x.........x.....'),sn:D('........x.......'),ch:D('..x...x...x..xx.'),sh:D('-.o.-.o.-.o.-.o.'),rim:D('...x......x.....')}],
 R2:['Ritmo lleno',{kick:D('x.........x..... x.....x.........'),sn:D('........x.......','........x.....o.'),ch:D('..x.-.x...x.-xx.'),sh:D('-.o.-.o.-.o.-.o.'),rim:D('...x......x..... .....x......x...'),tom:D3('............ .........o.x ............ ........oxo.')}],
 S1:['Sub',{sub:q('G1:12 .:4 .:16 Eb1:12 .:4 F1:8 .:8')}],
 W1:['Wub A',{wub:b3(R,w1),sub:b3(R,s1)}],W2:['Wub B',{wub:b3(R,w2),sub:b3(R,s2)}],
 K:['Golpes',{stab:ac(A,'...x............ ................',.5)}],A:['Niebla',{pad:ac(A,'x...............',1)}],F:['Flauta',{flauta:q('.:8 D5:8 F5:12 D5:4 .:8 Bb4:8 C5:12 A4:4')}],F2:['Flauta 2',{flauta:q('G5:12 F5:4 D5:16 Bb4:8 D5:8 C5:16')}],D:['Lluvia',{agua:q('G4:32 .:16 F4:16')}]}),
a:{Batería:'. R0 R0 R0 R1 R1 R2 R2 . R0 R1 R2 R1 R2 R2 R0',Bajos:'. . . . W1 W1 W1 W2 . . W1 W2 W1 W2 W2 S1',Golpes:'. K K K K K K K K K K K K K K K',Niebla:'A A A A . . A A A A . . A A A A',Flauta:'. . F F . . . F2 F F2 . . F F2 . F',Lluvia:'D . D . . D . . D . . D . . D .'},
au:[['stab','LOG',[[4,8.5],[16,11.5],[32,9],[52,12.5]]],['wub','LOG',[[16,7],[32,8],[40,7],[60,8.6]]]]},
/* ------------------------------------------------------------------ */
{n:'Madriguera',v:9,g:'Riddim',bpm:150,sw:0,d:'Un golpe de bajo por pulso, silencio y drop',m:[['geq',{b:[0,0,0.9,-3,0,0,0,0.4,2.4,0],out:0}],['cpx',{t:-3,r:1.6,k:10,a:0.03,l:0.12,g:0}],['clp',{t:-2,g:6.24,k:0.3271,o:1}],['lim',{g:2,c:-0.5,r:0.08,st:1}],['niv',{m:120}]],
c:{kick:['4:Kick limpio','kick'],sn:['4:Snare abierta','snare',{fx:[['fil',{t:'highpass',c:6.2175,q:0.7}],['cpx',{t:-6,r:3,k:6,a:0.0165,l:0.07,g:8}],['clp',{t:-4.2106,g:3.8699,k:0.4,o:2.9063}]]}],cl:['4:Clap trench','clap',{p:{dr:.15},fx:[HP(500)]}],ch:['4:Hat de pulso','hat'],lata:['4:Lata riddim','perc',{pan:-.3,fx:[RV(.15,.3)]}],cr:['4:Crash dubstep','oh'],
 sub:['5:Sub que se oye','sub'],boca:['5:Boca de metal','bass'],chapa:['5:Chapa doblada','bass'],canon:['5:Cañón sucio','bass'],hipo:['5:Hipo','bass'],chis:['5:Chispazo','bass'],cinta:['5:Cinta rota','bass'],cor:['5:Golpe en corcheas','bass',{fx:[LP(4800)]}],
 reese:['5:Reese ancho','pad',{fx:[HP(70),RV(.25,.7)]}],aire:['5:Sótano','pad'],aviso:['5:Alarma','lead2',{fx:[DL(.35),RV(.45,.9)]}],golpe:['5:Golpe grave','fx'],rev:['5:Reversa oscura','fx'],sube:['2:Despegue','fx']},
bus:[['Batería',['kick','sn','cl','ch','lata'],[['cpx',{t:-16.4147,r:5.4457,k:4,a:0.0149,l:0.14,g:5.7981}],['cpx',{t:-34,r:10,k:0,a:0.001,l:0.07,g:14,x:0.5}],['clp',{t:-9,g:-2.5904,k:0.35,o:0.5546}]]],['Bajos',['boca','chapa','canon','hipo','chis','cinta','cor'],[['fil',{t:'highpass',c:6.6301,q:0.7}],['ott',{d:0.05,u:0.5}],['cpx',{t:-8,r:3.8907,k:8,a:0.003,l:0.0225,g:5.9962}],['geq',{b:[0,0,-1.2,2.4,-4.9,-2.5,-0.5,7.5,7.7,-7.2],out:0}],['clp',{t:-7.1065,g:3.7938,k:0.5,o:2.0033}],['niv',{w:0.9}],['duk',{a:0.6897,l:0.5728,h:0.05,c:1.3,t:4,s:'kick',g:KD}],['duk',{a:0.4109,l:0.6,h:0.05,c:1.3,t:4,s:'sn',g:KD}]]],['Drop',['Bajos','sub'],[['cpx',{t:-13.0066,r:3.5,k:10,a:0.0167,l:0.05,g:0.4016}],['geq',{b:[0,-3.5,2.2,-4,4,3.1,1.8,2.5,1.1,3.4],out:0}],['ott',{d:0.3,u:0.6}],['dst',{a:0.0486,x:0.25}]]],['Atmósfera',['reese','aire','aviso'],[DK_(.9,.8,'kick',4,.04,1)]]],fx:{sub:[['cpx',{t:-12,r:3,k:6,a:0.01,l:0.12,g:2}],['duk',{a:0.9108,l:0.494,h:0.05,c:1.3,t:4,s:'kick',g:KD}]]},
p:(KK=D('x.......o.......'),E=['F1','F1','F1','F1'],A=['F3 Ab3 C4','F3 Ab3 C4','Db3 F3 Ab3','E3 G3 C4'],
 /* el sub entra después del kick y descansa en el pulso 4; cada 4 compases, un corte */
 u='.x__.x__.x__.... .x__.x__.3__.... .x__.x__.x__.... .3__.s__........',v='.x_x.x_x.x_x.x_. .x_x.x_x.3_3.... .x_x.x_x.x_x.x_. .3_3.s_s........')=>({
 I1:['Intro',{reese:q('F1:32 Ab1:16 G1:16'),aire:ac(A,'x...............',1)}],
 I2:['Intro con golpes',{kick:D('x...............................x...............................'),sn:D('........................x.......'),ch:D('x...x...x...x...'),cr:D(CR)}],
 I3:['Intro armada',{kick:D('x.......x.......'),sn:D('........x.......'),ch:D('x...x...x...x...'),cr:D(CR)}],
 PRE:['Asoma el bajo',{boca:b4(E,'x___............ ................ x___............ ........x___....'),chapa:b4(E,'................ ........x___.... ................ ................')}],
 V:['Aviso',{aviso:q('F4:6 E4:2 .:8 F4:6 Ab4:2 .:8 F4:6 E4:2 .:8 G4:6 E4:2 .:8')}],
 RO:['Subida de batería',{kick:UK(),sn:UPS}],
 GAP:['Silencio y aviso',{sn:D('x.x.x.x.x.x.x.x. xxxxxxxxxxxxxxxx ................ ................').map(n=>({...n,n:64+(n.s>>3),v:.6+n.s*.008})),kick:D('x.x.x.x.x.x.x.x. x.x.x.x.x.x.x.x. ................ ................'),hipo:q('.:44 F1:2 .:6 F1:2 .:2 F1:2 F1:2 .:4'),chis:q('.:36 F2:1 .:3 F2:1 .:23'),cr:D('................................x...............................')}],
 RI:['Fondo que se corta',{reese:cut(q('F1:32 Ab1:16 G1:16'),32),aire:cut(ac(A,'x...............',1),32)}],
 R1:['Ritmo',{kick:KK,sn:D('........x.......'),cl:D('........x.......'),ch:D('x...x...x...x...'),cr:D(CR)}],
 R2:['Ritmo con relleno',{kick:KK,sn:D('........x.......','........x...x.xx'),cl:D('........x.......'),ch:D('x...x...x...x...'),lata:D('......x.......x.'),cr:D(CR)}],
 B1:['Golpes A',{boca:b4(E,'x___....x___.... x___....x___.... x___....x___.... x___....x___....'),chapa:b4(E,'....x___....x___ ....x___........ ....x___....x___ ....x___........'),canon:b4(E,'................ ............x___ ................ ............x...'),hipo:b4(E,'................ ......x......... ................ ......x.........'),chis:b4(E,'................ ................ ................ ..............o.'),sub:b4(E,u)}],
 B2:['Golpes B',{chapa:b4(E,'x___....x___.... x___....x___.... x___....x___.... x___............'),boca:b4(E,'....x___........ ....x___....x___ ....x___........ ....x___........'),cinta:b4(E,'............x___ ................ ............o___ ........x_____..'),hipo:b4(E,'......x......... ................ ......x......... ................'),chis:b4(E,'................ ..............oo ................ ................'),sub:b4(E,u)}],
 B3:['Golpes C',{cinta:b4(E,'x___............ x___............ x___............ x___............'),boca:b4(E,'....x___x___.... ....x___x___.... ....x___x___.... ....x___........'),chapa:b4(E,'............x___ ............3___ ............x___ ................'),canon:b4(E,'................ ................ ................ ........x..x....'),chis:b4(E,'..............x. ................ ..............o. ...............o'),sub:b4(E,u)}],
 B4:['Corcheas',{cor:b4(E,'x___x___x___x___ x___x___........ x___x___x___x___ x___x___........'),boca:b4(E,'................ ........x___.... ................ ........x___....'),canon:b4(E,'................ ............x___ ................ ............x...'),chis:b4(E,'................ ................ ................ ..............o.'),sub:b4(E,v)}],
 B5:['Corcheas y cinta',{cor:b4(E,'x___x___........ x___x___x___x___ x___x___........ x___x___........'),cinta:b4(E,'........x___x___ ................ ........x___3___ ................'),chapa:b4(E,'................ ................ ................ ........x___....'),hipo:b4(E,'......x......... ................ ......x......... ................'),sub:b4(E,v)}],
 S:['Subida',{sube:q('F3:64'),rev:q('F3:32 F3:32')}],SC:['Subida que se corta',{sube:cut(q('G3:64'),32)}],Z:['Impacto',{golpe:q('F3:16 .:48')}]}),
a:{Batería:'. I2 I3 . RO GAP R1 R2 R1 R2 RO GAP R1 R2 R1 R2 .',Bajos:'. . . PRE . . B1 B2 B1 B3 . . B4 B2 B5 B3 .',Atmósfera:'I1 I1 I1 I1 I1 RI . . . . I1 RI . . . . I1',Aviso:'. V V . . . . . . . . . . . . . V',Efectos:'. Z . . S SC Z . Z . S SC Z . Z . Z'},
au:[['*','fx.niv.v',[[0,.45],[4,.86],[11.9,.88],[12,.62],[15.9,.72],[16,.8],[21.9,.98],[23.9,.92],[24,1],[39.9,1],[40,.8],[45.9,.98],[47.9,.92],[48,1],[63.9,1],[64,.8],[67.9,.3]]],['reese','LOG',[[0,7],[15.9,9.6],[21.9,12.5],[40,8.5],[45.9,12.5]]],['boca','p.mw',[[24,-.1],[39.9,.15],[48,0],[63.9,.25]]]]}
];
/* volumen de cada canal, igualado por medición */
const VOL={"Terraza":{"kick":0.681,"clap":0.387,"ch":0.28,"oh":0.241,"sh":0.208,"rim":0.555,"bajo":0.679,"piano":0.579,"pad":0.39,"lead":0.615,"sube":0.381,"Batería":0.877,"Música":0.877},"Medianoche":{"kick":0.679,"clap":0.508,"ch":0.525,"oh":0.634,"sh":0.243,"rim":0.604,"bajo":0.87,"ep":0.476,"pad":0.398,"piano":0.516,"pluck":0.639,"Batería":0.877,"Música":0.877},"Bodega":{"kick":0.575,"clap":0.371,"ch":0.226,"oh":0.237,"lata":0.191,"tom":0.225,"acid":0.555,"stab":1,"maq":0.365,"pad":0.396,"sube":0.384,"Retumbo":0.562,"Tops":0.877,"Synths":0.877},"Horizonte":{"kick":0.696,"clap":0.531,"ch":0.364,"oh":0.339,"sn":0.509,"bajo":0.72,"pluck":0.56,"gate":0.481,"super":0.421,"lead":0.602,"piano":0.414,"sube":0.386,"cae":0.506,"Batería":0.877,"Synths":0.877},"Doble filo":{"kick":0.558,"sn":0.44,"gh":0.535,"ch":0.251,"oh":0.481,"sh":0.186,"reese":0.549,"sub":0.654,"pad":0.417,"piano":0.425,"lead":0.487,"pluck":0.489,"sube":0.391,"Batería":0.877,"Bajos":0.877,"Música":0.877},"Grieta":{"kick":0.643,"sn":0.34,"cl":0.412,"ch":0.249,"oh":0.229,"sub":0.677,"garg":0.621,"wob":0.47,"metal":0.671,"tal":0.659,"pad":0.331,"caja":0.568,"lead":0.675,"sube":0.381,"laser":0.939,"Batería":0.877,"Bajos":0.877,"Ambiente":0.877},"Algodón":{"kick":0.587,"sn":0.359,"cl":0.268,"ch":0.253,"oh":0.223,"sub":0.667,"super":0.409,"acorde":0.428,"lead":0.649,"camp":0.431,"piano":0.47,"sube":0.383,"Batería":0.877,"Acordes":0.877,"Melodías":0.877},"Neón 88":{"kick":0.587,"sn":0.436,"ch":0.252,"oh":0.217,"tom":0.176,"bajo":0.97,"pad":0.315,"arp":0.693,"lead":0.47,"teclas":0.442,"Batería":0.877,"Synths":0.877},"Malecón":{"kick":0.775,"sn":0.549,"clap":0.417,"ch":0.449,"sh":0.204,"rim":0.521,"bajo":0.878,"mad":0.873,"fest":0.549,"pad":0.356,"silb":0.534,"sube":0.372,"Batería":0.877,"Música":0.877},"Martillo":{"kick":0.487,"clap":0.502,"sn":0.505,"oh":0.335,"ch":0.355,"bajo":0.84,"super":0.396,"lead":0.517,"piano":0.401,"pad":0.32,"sube":0.376,"cae":0.491,"Batería":0.877,"Synths":0.877},"Colmillo":{"kick":0.222,"sn":0.157,"cl":0.095,"ch":0.092,"cr":0.083,"sub":0.26,"yoi":0.181,"gru":0.189,"moto":0.174,"chi":0.15,"pad":0.132,"caja":0.323,"lead":0.231,"sube":0.14,"Batería":0.877,"Bajos":0.877,"Ambiente":0.877},"Engranaje":{"kick":0.198,"sn":0.159,"cl":0.1,"ch":0.089,"cr":0.071,"sub":0.232,"rid":0.171,"mar":0.129,"yoi":0.115,"pad":0.128,"camp":0.282,"sube":0.133,"Batería":0.877,"Bajos":0.877},"Avispero":{"kick":0.186,"sn":0.144,"cl":0.092,"ch":0.077,"cr":0.07,"sub":0.244,"mar":0.119,"moto":0.116,"chi":0.1,"alarma":0.199,"pad":0.119,"sube":0.128,"Batería":0.877,"Bajos":0.877},"Cielo roto":{"kick":0.32,"sn":0.177,"cl":0.129,"ch":0.138,"cr":0.107,"sub":0.322,"super":0.213,"yoi":0.3,"lead":0.289,"piano":0.225,"pluck":0.294,"pad":0.207,"sube":0.216,"Batería":0.877,"Acordes":0.877,"Melodías":0.877},"Abismo":{"kick":0.369,"sn":0.352,"ch":0.169,"sh":0.172,"rim":0.499,"tom":0.143,"sub":0.487,"wub":0.539,"stab":0.446,"pad":0.271,"flauta":0.377,"agua":0.278,"Batería":0.877,"Fondo":0.877},"Madriguera":{"kick":0.71,"sn":1,"cl":0.15,"ch":0.179,"lata":0.148,"cr":0.167,"sub":0.76,"boca":0.459,"chapa":0.48,"canon":0.592,"hipo":0.152,"chis":0.79,"cinta":0.5,"cor":0.623,"reese":0.487,"aire":0.426,"aviso":0.582,"golpe":0.451,"rev":0.462,"sube":0.364,"Batería":0.968,"Bajos":0.879,"Atmósfera":0.877,"Drop":0.82}};
const NM={kick:'Kick',sn:'Snare',clap:'Clap',cl:'Clap',ch:'Hat',oh:'Hat abierto',sh:'Shaker',rim:'Rim',gh:'Fantasma',tom:'Tom',cr:'Crash',ride:'Ride',lata:'Lata',bajo:'Bajo',sub:'Sub',lead:'Lead',piano:'Piano',pad:'Pad',arp:'Arpegio',pluck:'Pluck',ep:'Teclas',teclas:'Teclas',super:'Sierras',sube:'Subida',cae:'Caída'};
/* si una canción cambia, v la distingue de las copias ya guardadas */
for(const z of SONGS)z.id=z.n+(z.v||"");
window.EJ={list:SONGS,vol:VOL,make(i,{mk,getP,pnm,cpy,PD,mfx,COL,pat,base0,uid,nk,par,wS}){const z=SONGS[i];mk.i=0;const ids={},ch=[],T={},V=VOL[z.n]||{};
 for(const[k,[pre,role,o={}]]of Object.entries(z.c)){const g=getP(pre),n=pnm(pre),q=mk('synth',NM[k]||n,{inst:n,pk:pre,b:g.b,vol:V[k]??.6,pan:o.pan||0,p:{...(g.sy?cpy(g.p):{...PD,...g.p}),...o.p}});if(g.sy)q.sy=g.sy;const x=(z.fx?.[k]||[]),u=[...(o.fx||[]),...x];q.fx=u.map(([k,p])=>mfx(k,p));for(const[f,p]of g.fx||[])if(!u.some(y=>y[0]==f))q.fx.unshift({...mfx(f,p),pr:1});q.role=role;ids[k]=q.id;T[k]=q;ch.push(q)}
 for(const[n,m,fx,o={}]of z.bus){const q=mk('bus',n,{vol:V[n]??.877,color:COL[(ch.length+3)%8],fx:fx.map(([k,p])=>mfx(k,p))});if(o.role)q.role=o.role;ids[n]=q.id;T[n]=q;for(const k of m)T[k].sn={[q.id]:1};for(const k in o.send||{})T[k].sn={...(T[k].sn||{'*':1}),[q.id]:o.send[k]};ch.push(q)}
 for(const q of ch)for(const f of q.fx)if(f.k=='duk'&&f.p.s)f.p.s=ids[f.p.s];
 const P={},pats=[];for(const[k,[n,c]]of Object.entries(z.p())){const o={};for(const x in c){if(!ids[x])throw Error(z.n+': '+x);o[ids[x]]=c[x]}pats.push(P[k]=pat(n,4,o,pats.length))}
 const s=base0(z.n,ch,pats);s.bpm=z.bpm;s.swing=z.sw;s.mv=.96;s.ej=z.id;let l=0,end=0;for(const k in z.a){z.a[k].split(' ').forEach((w,i)=>{end=Math.max(end,i);if(w!='.'){if(!P[w])throw Error(z.n+': '+w);s.clips.push({id:uid(),l,b:i*4,p:P[w].id})}});l++}s.bars=(end+1)*4+4;s.fx=(z.m||[]).map(([k,p])=>mfx(k,p));s.auto=[];s.loop={on:0,a:0,b:4};
 wS(s,()=>{for(const[c,k,pts]of z.au){const q=c=='*'?s:T[c];let key=k;if(k.startsWith('fx.')){const[,f,p]=k.split('.');key='fx#'+q.fx.find(x=>x.k==f).id+'.p.'+p}const a={id:uid(),ch:c=='*'?'*':q.id,k:key,on:1,pts:[]},pr=par(a);if(!pr)throw Error(z.n+' auto '+k);a.pts=pts.map(([b,v,r])=>({t:b*16,v:nk(pr,r?q.vol*v:v)}));s.auto.push(a)}});
 for(const q of ch)delete q.role;return s}};
}
