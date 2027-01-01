// Motor de audio de Pulso. Un solo proceso hace voces, samples, efectos y mezcla.
// Sin librerías: se compila a WebAssembly y también sirve en C++ nativo.
typedef unsigned int u32;
#define EX extern "C" __attribute__((visibility("default")))
#define IN static inline __attribute__((always_inline))
#if defined PULSO_VST || defined PULSO_GRANDE
const int VN = 1024, CN = 1025, FN = 64, EN = 65536, SLN = 8192, RPN = 32768; // en la PC: mil canales más el máster
#else
const int VN = 256, CN = 64, FN = 12, EN = 4096, SLN = 768, RPN = 4096;
#endif
// En la PC los canales se reparten entre varios núcleos: lo que un canal usa de borrador es propio de cada hilo
#ifdef PULSO_VST
#define HL thread_local
#else
#define HL
#endif
const int B = 128, MASTER = 63, TN = 2048, MIP = 11; // el máster siempre es el 63; en la PC los canales siguen del 64 en adelante
const float PI = 3.14159265f;
// pasar a entero: fuera de rango da 0 en todos los procesadores, como en WebAssembly
#ifdef __wasm__
#define U32(x) ((u32)(x))
#else
IN u32 U32(double x) { return x >= 0 && x < 4294967296. ? static_cast<u32>((long long)x) : 0; }
#endif
static float SR = 44100, ISR = 1 / 44100.f, SPS = .14f;
static double now0 = 0;

IN float ab(float x) { return __builtin_fabsf(x); }
IN float mn(float a, float b) { return a < b ? a : b; }
IN float mx(float a, float b) { return a > b ? a : b; }
IN float cl(float x, float a, float b) { return mn(b, mx(a, x)); }
IN float ex2(float x) {
  if (x < -120) return 0;
  float f = __builtin_floorf(x + .5f), r = x - f; // cerca de cero debe ser exacto: de aquí salen los apagados largos
  union { int i; float f; } u; u.i = ((int)f + 127) << 23;
  return u.f * (1 + r * (.6931472f + r * (.2402265f + r * (.0555041f + r * (.0096181f + r * .0013334f)))));
}
IN float ex(float x) { return ex2(x * 1.442695f); }
IN float lg2(float x) {
  union { float f; int i; } u; u.f = x; int e = (u.i >> 23) - 127; u.i = (u.i & 0x7fffff) | 0x3f800000;
  float m = u.f; if (m > 1.41421356f) { m *= .5f; e++; }
  float t = (m - 1) / (m + 1), q = t * t; return e + 2.8853901f * t * (1 + q * (.3333333f + q * (.2f + q * .142857f)));
}
IN float db(float x) { return ex2(x * .166096f); }
IN float th(float x) { x = cl(x, -3, 3); float q = x * x; return x * (27 + q) / (27 + 9 * q); }

static float sinT[TN + 1], wt[3][MIP][TN + 1];           // 0 sierra, 1 cuadrada, 2 triángulo
IN float sn(float t) { t -= __builtin_floorf(t); float p = t * TN; int i = (int)p; return sinT[i] + (sinT[i + 1] - sinT[i]) * (p - i); }
static float os[4][16];
static HL u32 rs = 22222;
IN float rnd() { rs = rs * 1664525u + 1013904223u; return (int)rs * 4.6566e-10f; }

struct Fx { int type, on; float p[4], q[4]; float *m; u32 w; float s[16]; float t1; };
struct Ch {
  float P[24], Q[200]; float gT, g, pT, pan, gaT, ga; int nfx; Fx fx[FN];
  float L[B], R[B]; int used; float idle, peak, last, pl, pr; int mono;
  double trg, trg0; int mvd; float oL, oR, jL, jR; int det; float dl1, dl2, de1, de2; int scn; float sc[16]; u32 rs; float cost; // último disparo, para el ducking
};
static Ch C[CN]; static int nM = 64; /* hasta qué canal se usa, contando el máster */ EX int canales() { return nM; } static int nC = 0, scopeCh = -1; static float scope[4096]; static int scopeW = 0;
enum { W1, W2, U1, U2, O1, O2, MIX, DET, WID, NOI, FT, CUT, RES, ENV, DRV, A_, D_, S_, R_, LT, LR, LA, MONO, GL };

struct Slot { short *d; int n, ch; float sr; };
static Slot SL[SLN];

enum { SYN = 1, SMP, CLP, CLK, PRI, PNO, MAR };
struct V {
  int k, ch, id, st, u[2], hat, rel, bye; double t, tr, off; u32 age;
  float n, v, e, kg, gl, fe, lf, tv, drv0; u32 ph[14]; float l1, l2, r1, r2, amp;
  int sl; double pos, inc, end; float fi, fo; float nd, ki, fa, fb, pn; double p0; // slide: cuánto cambia el tono en este bloque y el paso por muestra
};
static V vs_[VN]; static int nv = 64; // voces a la vez: 64 en el celular, 256 en la PC
static struct { V *begin() { return vs_; } V *end() { return vs_ + nv; } operator V *() { return vs_; } } vs; EX void voz(int n) { nv = n < 8 ? 8 : n > VN ? VN : n; } static u32 ages = 0;
struct Ev { double t; int k, ch, sl, id, fl; float n, v, d, o; int on; float fa, fb, fp, pn; };
static Ev ev[EN]; static int evn = 0;

// ---------- plugins externos (solo PC) ----------
// Una nota de plugin ocupa una voz que no suena: solo recuerda cuándo soltarla. El sonido lo pone el plugin.
enum { VSN = 8, VSTF = 17 };
#ifdef PULSO_VST
static VGan vst_ = {}; static VCtx vx = {120, 0, 0, 0}; static int vi_[CN], vk_[CN], vkn = 0; struct Dl { float *b; int n, p; }; static Dl dl_[CN]; // espera de cada canal para llegar junto con los que pasan por plugins con atraso
 static void vstk(int c, int a) { a = a != 0; vkn += a - vk_[c]; vk_[c] = a; }
 EX void vsti(int c, int i) { vi_[c] = i + 1; }
static void vOff(V &v, int o) { if (vst_.evento) vst_.evento(v.sl, 0, o, v.id, (int)(v.e + .5f), 0); v.k = 0; }
static void vsn(V &v, int o, double t0) { if (vst_.evento && v.nd != 0) vst_.evento(v.sl, 2, 0, v.id, (int)(v.e + .5f), v.n + v.nd * B - v.e); if (v.bye) vOff(v, 0); else if (v.tr < t0 + B * (double)ISR) { int p = (int)((v.tr - t0) * SR); vOff(v, p < o + 1 ? (o + 1 < B ? o + 1 : B - 1) : p < B ? p : B - 1); } }
#endif
// ---------- slide por nota ----------
// Una nota que ya suena resbala sin volver a atacar. Se guarda por número de nota, así cada una de un acorde va por su lado.
struct Sd { int id, st; double t, e; float n, n0; }; static Sd sd_[128]; static int sdn = 0;
EX void slide(int id, double t, float d, float n) { if (sdn < 128) sd_[sdn++] = {id, 0, t, t + (d > .002f ? d : .002f), n, 0}; }
static void slides(double t0) {
  double end = t0 + B * (double)ISR; int k = 0; for (V &v : vs) v.nd = v.ki = 0;
  for (int i = 0; i < sdn; i++) { Sd &s = sd_[i]; if (s.t >= end) { sd_[k++] = s; continue; } float x = s.e <= end ? 1 : (float)((end - s.t) / (s.e - s.t)); x = x * x * (3 - 2 * x);
    for (V &v : vs) if (v.k && v.id == s.id) { if (!s.st) { s.st = 1; s.n0 = v.n; } float y = s.n0 + s.n * x - v.n; v.nd = y / B; v.ki = ex2(y / (12 * B)) - 1; }
    if (s.e > end) sd_[k++] = s; }
  sdn = k;
}
static int sdu = 0;
static void slid() { for (V &v : vs) if (v.nd != 0) v.n += v.nd * B; }
EX void init(float sr) {
  SR = sr; ISR = 1 / sr;
  double c = 1, s = 0; const double dc = 0.99999529380957619, ds = 0.0030679567629659761;
  for (int i = 0; i <= TN; i++) { sinT[i] = s; double k = s * dc + c * ds; c = c * dc - s * ds; s = k; }
  sinT[TN] = 0;
  for (int m = 0; m < MIP; m++) for (int h = 1, H = mx(1, 1023 >> m); h <= H; h++) {
    float a = (h & 1 ? 2.f : -2.f) / (h * PI), q = h & 1 ? 4.f / (h * PI) : 0, t = h & 1 ? ((h & 3) == 1 ? 8.f : -8.f) / (h * h * PI * PI) : 0;
    for (int i = 0; i < TN; i++) { float x = sinT[h * i & (TN - 1)]; wt[0][m][i] += a * x; wt[1][m][i] += q * x; wt[2][m][i] += t * x; }
  }
  for (int w = 0; w < 3; w++) for (int m = 0; m < MIP; m++) wt[w][m][TN] = wt[w][m][0];
  // filtro para trabajar a 4 veces la frecuencia: sinc con ventana de Blackman, cada fase suma 1
  for (int j = 0; j < 49; j++) { float t = (j - 24) / 4.f, x = j == 24 ? 1 : sn((j - 24) / 8.f) / (PI * t), y = (j + .5f) / 49; os[j & 3][j >> 2] = x * (.42f - .5f * sn(y + .25f) + .08f * sn(2 * y + .25f)); }
  for (int p = 0; p < 4; p++) { float a = 0; for (float v : os[p]) a += v; for (float &v : os[p]) v /= a; }
  for (int i = 0; i < CN; i++) { C[i].idle = 99; C[i].last = -1; C[i].trg = C[i].trg0 = -1e9; C[i].ga = C[i].gaT = 1; C[i].rs = 22222u + i * 2654435761u; }
  C[MASTER].gT = C[MASTER].g = 1;
}
// ---------- ruteo ----------
// Cada canal guarda a quién envía y cuánto. Se procesan en orden: primero quien envía, después quien recibe.
static float sT[CN][CN], sG[CN][CN]; static unsigned short sd[CN][CN], ord_[CN]; static int ns[CN], nO = 0;
EX void rtClear() { nO = 0; for (int c = 0; c < nM; c++) for (int k = 0; k < ns[c]; k++) sT[c][sd[c][k]] = 0; }
EX void rtOrd(int c) { if (c >= 0 && c < CN && nO < CN) { ord_[nO++] = c; if (c >= nM) nM = c + 1; } }
EX void rtSet(int c, int d, float g) { int k = 0; while (k < ns[c] && sd[c][k] != d) k++; if (k == ns[c]) { sd[c][ns[c]++] = d; sG[c][d] = 0; } sT[c][d] = g; if (C[c].idle >= 2.5f) sG[c][d] = g; }
// posición musical: en el instante t suena el paso s; se aplica cuando llega ese instante
struct Bt { double t, s, sp; }; static Bt bt, btN; static int btOn = 0, btW = 0;
EX void beat(double t, double st, double sp) { if (sp <= 0) { btOn = btW = 0; return; } btN = {t, st, sp}; if (!btOn) { bt = btN; btOn = 1; btW = 0; } else btW = 1; }
static float dkPh = -1, dkG = 1; EX float duckP() { return dkPh; } EX float duckG() { return dkG; }
// ---------- automatización ----------
// Tramos cortos con valor inicial y final. k: 0 volumen, 1 paneo, 2 sinte P[a], 3 efecto a, control b
struct Rp { double t; float d; int c, k, a, b; float v0, v1; };
static Rp rp[RPN]; static int rn = 0;
EX void ramp(double t, float d, int c, int k, int a, int b, float v0, float v1) { if (rn < RPN) rp[rn++] = {t, d, c, k, a, b, v0, v1}; }
EX float *gp(int c) { return &C[c].gT; }
EX float *fxp(int c, int i) { Fx &f = C[c].fx[i]; return f.type >= 8 /* PEQ */ ? f.m : f.p; }
EX void gaSet(int c, float v) { C[c].gaT = v; }
static void ramps() {
  double end = now0 + B * (double)ISR; int k = 0;
  for (int i = 0; i < rn; i++) {
    Rp &r = rp[i]; if (r.t >= end) { rp[k++] = r; continue; }
    float x = cl((float)(end - r.t) / r.d, 0, 1), v = r.v0 + (r.v1 - r.v0) * x; Ch &c = C[r.c];
    if (r.k == 0) c.gaT = v; else if (r.k == 1) c.pT = v; else if (r.k == 2) c.P[r.a] = v; else if (r.k == 4) c.Q[r.a] = v; else if (r.a < c.nfx) { float *p = fxp(r.c, r.a); if (p) p[r.b] = v; }
    if (x < 1) rp[k++] = r;
  }
  rn = k;
}
EX void setSps(float s) { SPS = s; }
EX float *chp(int c) { return C[c].P; }
EX float *chq(int c) { return C[c].Q; }
EX void chset(int c, float g, float p, int snap) { C[c].gT = g; C[c].pT = p; if (snap) { C[c].g = g; C[c].pan = p; } if (c != MASTER && c >= nC) nC = c + 1; if (c >= nM) nM = c + 1; }
EX void chreset(int c) { for (int i = 0; i < nv; i++) if (vs[i].k && vs[i].ch == c) { if (vs[i].k == 8) vs[i].bye = 1; else vs[i].k = 0; } for (int i = 0; i < evn; i++) if (ev[i].ch == c) ev[i].on = 0; C[c].nfx = 0; C[c].idle = 99; C[c].last = -1; C[c].trg = C[c].trg0 = -1e9; C[c].det = 0; C[c].rs = 22222u + c * 2654435761u; ns[c] = 0; for (int i = 0; i < nM; i++) sT[c][i] = sG[c][i] = sT[i][c] = sG[i][c] = 0; }
static int visFx = -1; EX void setScope(int c, int f) { scopeCh = c; visFx = f; }
EX float *scopeP() { return scope; }
EX float peakL(int c) { float p = C[c].pl; C[c].pl = 0; return p; }
EX float peakR(int c) { float p = C[c].pr; C[c].pr = 0; return p; }
EX float peak(int c) { float p = C[c].peak; C[c].peak = 0; return p; }
EX int voices() { int n = evn; for (int i = 0; i < nv; i++) n += vs[i].k != 0; return n; }
EX void slot(int i, short *d, int n, int ch, float sr) { for (int k = 0; k < nv; k++) if ((vs[k].k == SMP || vs[k].k == CLP || vs[k].k == PNO) && vs[k].sl == i) vs[k].k = 0; SL[i] = {d, n, ch, sr}; }

// ---------- efectos ----------
enum { REV = 1, DLY, NIV, FIL, CMP, DST, CHO, PEQ, GEQ, TUNE, DUCK, LIM, CPX, OTT, CLIP, SPEC };
const int TI = 8192, TX = 160; static float tIn = 0, tOut = 0; static HL int vis = 0;
const int DL = 131072, RVN = 8192, LZ = 1024, LW = 64;
EX int fxsize(int t) { return t == REV ? (RVN * 8 + 2048 * 4) * 4 : t == DLY ? DL * 2 * 4 : t == CHO ? 8192 * 2 * 4 : t == CMP ? 512 * 2 * 4 : t == TUNE ? (TX + TI * 3 + 4096) * 4 : t == DUCK || t == 17 ? 96 * 4 : t == LIM || t == CPX ? (96 + LZ + 16) * 4 : t == OTT ? (96 + 96) * 4 : t == CLIP ? (96 + 192) * 4 : t >= PEQ ? 96 * 4 + 36 * 4 * 8 : 0; }
EX void setN(int c, int n) { C[c].nfx = n; }
// cambia un efecto de lugar con todo su estado, para no cortar colas ni ecos
EX void fxmove(int c, int i, int j) {
  Fx *f = C[c].fx, t = f[i]; int d = i < j ? 1 : -1; for (int k = i; k != j; k += d) f[k] = f[k + d]; f[j] = t;
  C[c].mvd = 1;
  for (int k = 0; k < rn; k++) if (rp[k].c == c && rp[k].k == 3) { int &a = rp[k].a; if (a == i) a = j; else if (d > 0 && a > i && a <= j) a--; else if (d < 0 && a >= j && a < i) a++; }
}
EX void setFx(int c, int i, int t, int on, float *m, int fresh, float a, float b, float d, float e) {
  Fx &f = C[c].fx[i]; f.on = on; f.p[0] = a; f.p[1] = b; f.p[2] = d; f.p[3] = e;
  if (fresh) { f.type = t; f.m = m; f.w = 0; f.t1 = 0; for (float &x : f.s) x = 0; for (int k = 0; k < 4; k++) f.q[k] = f.p[k]; int n = fxsize(t) / 4; for (int k = 0; k < n; k++) m[k] = 0; }
}
// Ecualizadores. Usan doble precisión para que los cortes en graves no metan ruido.
// Memoria: 48 valores pedidos, 48 suavizados y el estado de cada filtro.
struct Bq { double b0, b1, b2, a1, a2; };
enum { LC48, LC12, LSH, BELL, NOTCH, HSH, HC12, HC48, BAND };
static Bq rbj(int t, float f, float g, float q) {
  double y = cl(f, 10, SR * .49f) * ISR * 1.5707963267948966, z = y * y; // un cuarto del ángulo, luego se duplica dos veces
  double s = y * (1 - z / 6 * (1 - z / 20 * (1 - z / 42 * (1 - z / 72)))), c = 1 - z / 2 * (1 - z / 12 * (1 - z / 30 * (1 - z / 56 * (1 - z / 90))));
  double s2 = 2 * s * c, c2 = 1 - 2 * s * s; s = 2 * s2 * c2; double v = 2 * s2 * s2; c = 1 - v; // v = 1 - cos, exacto en graves
  double al = s / (2 * q), A = ex2(g * .0830482f), i, m;
  switch (t) {
    case LC48: case LC12: i = 1 / (1 + al); m = (2 - v) * .5 * i; return {m, -2 * m, m, -2 * c * i, (1 - al) * i};
    case HC12: case HC48: i = 1 / (1 + al); m = v * .5 * i; return {m, 2 * m, m, -2 * c * i, (1 - al) * i};
    case NOTCH: i = 1 / (1 + al); return {i, -2 * c * i, i, -2 * c * i, (1 - al) * i};
    case BAND: i = 1 / (1 + al); return {al * i, 0, -al * i, -2 * c * i, (1 - al) * i};
    case BELL: i = 1 / (1 + al / A); return {(1 + al * A) * i, -2 * c * i, (1 - al * A) * i, -2 * c * i, (1 - al / A) * i};
  }
  double k = t == LSH ? 1 : -1, b = 2 * __builtin_sqrt(A) * al, p = A + 1, n = A - 1; i = 1 / (p + k * n * c + b);
  return {A * (p - k * n * c + b) * i, k * 2 * A * (n - k * p * c) * i, A * (p - k * n * c - b) * i, -k * 2 * (n + k * p * c) * i, (p + k * n * c - b) * i};
}
static void bq(const Bq &q, float *L, float *R, double *z) {
  double a = z[0], b = z[1], c = z[2], d = z[3];
  for (int i = 0; i < B; i++) { double x = L[i], y = q.b0 * x + a; a = q.b1 * x - q.a1 * y + b + 1e-30; b = q.b2 * x - q.a2 * y; L[i] = y; x = R[i]; y = q.b0 * x + c; c = q.b1 * x - q.a1 * y + d + 1e-30; d = q.b2 * x - q.a2 * y; R[i] = y; }
  z[0] = a; z[1] = b; z[2] = c; z[3] = d;
}
static void peq(float *m, float *L, float *R) { // 8 bandas de [activa, tipo, log2 Hz, dB, Q]; 40 escala, 41 salida dB, 42 banda a solas
  float *X = m, *Y = m + 48; double *z = (double *)(m + 96); static const float BW[4] = {.5098f, .6013f, .9f, 2.5629f};
  for (int i = 0; i < 48; i++) Y[i] += (X[i] - Y[i]) * .25f;
  int solo = (int)X[42];
  if (solo) { float *b = Y + (solo - 1) * 5; bq(rbj(BAND, ex2(b[2]), 0, mx(.7f, b[4])), L, R, z + 32 * 4); return; }
  for (int k = 0; k < 8; k++) {
    float *b = Y + k * 5; double *q = z + k * 16; int t = (int)X[k * 5 + 1]; if (X[k * 5] < .5f) { for (int i = 0; i < 16; i++) q[i] = 0; continue; }
    float f = ex2(b[2]), g = b[3] * Y[40];
    if (t == LC48 || t == HC48) for (int j = 0; j < 4; j++) bq(rbj(t, f, 0, j == 3 ? BW[3] * b[4] * 1.4142f : BW[j]), L, R, q + j * 4);
    else if (t < LSH || t == NOTCH || t > HSH || ab(g) > .01f) bq(rbj(t, f, g, b[4]), L, R, q); else for (int i = 0; i < 4; i++) q[i] = 0;
  }
  float o = db(Y[41]); for (int i = 0; i < B; i++) { L[i] *= o; R[i] *= o; }
}
// ---------- voz afinada ----------
// Detecta el tono (YIN) y rearma la voz con granos de dos periodos (PSOLA): cambia la nota sin cambiar el timbre.
// Pedido X: 0 fuerza, 1 tiempo, 2 mezcla, 3 notas permitidas, 4 semitonos, 5 timbre, 6 nota fija, 7-12 dos armonías [grados, nivel, paneo], 13 ruido, 14 eses
struct Tn { double w, am, os[3]; int cnt, vo, run; float per, m, note, cor, mix, lp, lvl, fl, gg, hold, h1, h2, eh, ef, dg, y; };
static int okn(int n, int mask) { return mask >> (((n % 12) + 12) % 12) & 1; }
static float near(float m, int mask) { int c = (int)__builtin_floorf(m + .5f); for (int d = 0; d < 7; d++) { int a = c + d, b = c - d; bool x = okn(a, mask), y = okn(b, mask); if (x && y) return ab(a - m) <= ab(b - m) ? a : b; if (x) return a; if (y) return b; } return c; }
static float deg(float n, int d, int mask) { int c = (int)n, s = d > 0 ? 1 : -1; for (int k = 0; k != d;) { c += s; if (okn(c, mask)) k += s; } return c; }
static void detect(Tn &t, const float *dec, const float *X) {
  static HL float a[1200], d[420]; const float R2 = SR * .5f; const int W = R2 * .028f, mxl = R2 / 70, mnl = R2 / 950, n = W + mxl + 2; u32 e = U32(t.w * .5);
  float en = 0; for (int i = 0; i < n; i++) { a[i] = dec[(e - n + i) & 4095]; en += a[i] * a[i]; }
  int best = 0; float ap = 1;
  if (en / n > 1e-7f) {
    float cum = 0; d[0] = 1;
    for (int k = 1; k <= mxl; k++) { float q = 0; const float *b = a + k; for (int i = 0; i < W; i++) { float x = a[i] - b[i]; q += x * x; } cum += q; d[k] = q * k / (cum + 1e-12f); }
    for (int k = mnl; k < mxl; k++) if (d[k] < .14f) { while (k + 1 < mxl && d[k + 1] < d[k]) k++; best = k; break; }
    if (!best) { float lo = .3f; for (int k = mnl; k < mxl; k++) if (d[k] < lo) { lo = d[k]; best = k; } }
    if (best) ap = d[best];
  }
  if (!best || best <= mnl) { if (t.vo > 0) t.vo--; return; } (void)ap;
  float p0 = d[best - 1], p1 = d[best], p2 = d[best + 1], q = p0 - 2 * p1 + p2, lag = (best + (q > 1e-9f ? cl(.5f * (p0 - p2) / q, -.5f, .5f) : 0)) * 2;
  bool nu = !t.vo; t.vo = 3; t.per = lag; float m = 69 + 12 * lg2(SR / lag / 440); int mask = (int)X[3];
  float n1 = near(m, mask); if (nu || ab(m - t.note) > ab(m - n1) + .3f || !okn((int)t.note, mask)) t.note = n1;
  t.m = m; float c = t.note - m; if (nu) t.cor = X[1] < .02f ? c : 0; t.cor += (c - t.cor) * (X[1] < .001f ? 1 : 1 - ex(-256 * ISR / X[1]));
}
IN float rd(const float *b, double p) { double f = __builtin_floor(p); int i = (int)(long long)f; float k = p - f; return b[i & (TI - 1)] * (1 - k) + b[(i + 1) & (TI - 1)] * k; }
static void tune(float *mm, float *L, float *R) {
  const float *X = mm; Tn &t = *(Tn *)(mm + 96); float *in = mm + TX, *ol = in + TI, *or_ = ol + TI, *dec = or_ + TI; const int D = (int)(SR * .0295f);
  if (!t.run) { t.run = 1; t.w = TI; t.gg = t.dg = 1; t.fl = .004f; t.mix = X[2]; t.per = SR * .005f; for (double &o : t.os) o = t.w; }
  double w0 = t.w; float ka = 1 - ex(-ISR / .004f), kl = 1 - ex(-2 * PI * 5200 * ISR), kr = ex2(3 * ISR), k6 = 1 - ex(-ISR / .006f), kc = 1 - ex(-ISR / .1f), ko = 1 - ex(-ISR / .003f);
  for (int i = 0; i < B; i++) {
    float x = (L[i] + R[i]) * .5f + 1e-20f; t.lvl += (x * x - t.lvl) * ka;
    if (X[13] > .5f) { // el piso de ruido se aprende solo en los silencios
      float v = __builtin_sqrtf(t.lvl); if (v > 3e-5f) { if (v < t.fl) t.fl += (v - t.fl) * .0006f; else if (!t.vo) t.fl = mn(t.fl * kr, .012f); } t.fl = mx(t.fl, 2e-4f);
      if (v > mx(t.fl * (t.vo ? 1.6f : 3.2f), .0012f)) t.hold = .12f; else t.hold -= ISR; float g = t.hold > 0 ? 1 : .03f; t.gg += (g - t.gg) * (g > t.gg ? ko : kc); x *= t.gg;
    }
    if (X[14] > .5f) { t.h1 += (x - t.h1) * kl; t.h2 += (t.h1 - t.h2) * kl; float h = x - t.h2; t.eh += (h * h - t.eh) * k6; t.ef += (x * x - t.ef) * k6; float q = t.eh / (t.ef + 1e-9f), g = q > .45f && t.eh > 1e-6f ? mx(.3f, 1 - (q - .45f) * 1.6f) : 1; t.dg += (g - t.dg) * k6; x = t.h2 + h * t.dg; }
    u32 q = (u32)w0 + i; in[q & (TI - 1)] = x; t.lp += (x - t.lp) * .55f; if (q & 1) dec[(q >> 1) & 4095] = t.lp;
  }
  t.w += B; t.cnt += B; if (t.cnt >= 256) { t.cnt = 0; detect(t, dec, X); }
  bool vo = t.vo > 0; float fm = vo ? X[5] : 1, P = vo ? t.per : SR * .005f, lead = t.m + X[4] + X[0] * t.cor; if (X[6] > 0) lead = X[6];
  for (int k = 0; k < 3; k++) {
    float lv = k ? X[7 + (k - 1) * 3 + 1] : 1, pn = k ? X[7 + (k - 1) * 3 + 2] : 0;
    if (k && (!vo || lv <= 0)) { t.os[k] = t.os[0]; continue; }
    float om = lead; if (k) om += deg(t.note, (int)X[7 + (k - 1) * 3], (int)X[3]) - t.note;
    float T = vo ? cl(SR / (440 * ex2((om - 69) / 12)), P * .3f, P * 3) : P, H = P / fm, gn = mn(T / H, 1.25f) * lv, gl = gn * mn(1, 1 - pn), gr = gn * mn(1, 1 + pn); if (t.os[k] < w0) t.os[k] = w0;
    while (t.os[k] - H < w0 + B) {
      double o = t.os[k], ta = o - D, c = ta;
      if (vo) { // busca el pulso de la voz más parecido al anterior, para que los granos encajen
        int n = (int)__builtin_floor((ta - t.am) / P + .5); if (n > 6 || n < -6) t.am = ta; else if (n) {
          double q = t.am + n * (double)P; int S = mx(2, P * .12f), h = P * .5f, bo = 0; float bs = -1e9f; for (int z = -S; z <= S; z++) { float s = 0, e = 1e-9f; int a0 = (int)(long long)t.am, b0 = (int)(long long)(q + z); for (int j = -h; j < h; j += 3) { float y = in[(b0 + j) & (TI - 1)]; s += in[(a0 + j) & (TI - 1)] * y; e += y * y; } s = s > 0 ? s * s / e : -1; if (s > bs) { bs = s; bo = z; } } t.am = q + bo; }
        c = t.am;
      } else t.am = ta;
      long long a = (long long)__builtin_ceil(o - H), b = (long long)__builtin_floor(o + H);
      for (long long j = a; j <= b; j++) { float d = j - o, v = rd(in, c + d * fm) * (.5f + .5f * sn(d / H * .5f + .25f)); int q = (int)(j & (TI - 1)); ol[q] += v * gl; or_[q] += v * gr; }
      t.os[k] += T;
    }
  }
  for (int i = 0; i < B; i++) { int q = ((u32)w0 + i) & (TI - 1); t.mix += (X[2] - t.mix) * .002f; float dr = in[(q - D) & (TI - 1)] * (1 - t.mix); L[i] = dr + ol[q] * t.mix; R[i] = dr + or_[q] * t.mix; ol[q] = or_[q] = 0; }
  if (vis) { tIn = vo ? t.m : 0; tOut = vo ? lead : 0; }
}
EX float tunIn() { return tIn; }
EX float tunOut() { return tOut; }
static void geq(float *m, float *L, float *R) { // 10 ganancias en octavas; 10 salida dB
  float *X = m, *Y = m + 48; double *z = (double *)(m + 96); float f = 31.25f;
  for (int i = 0; i < 11; i++) Y[i] += (X[i] - Y[i]) * .25f;
  for (int k = 0; k < 10; k++, f *= 2) if (ab(Y[k]) > .01f) bq(rbj(BELL, f, Y[k], 1.41f), L, R, z + k * 4); else for (int i = 0; i < 4; i++) z[k * 4 + i] = 0;
  float o = db(Y[10]); for (int i = 0; i < B; i++) { L[i] *= o; R[i] *= o; }
}
struct Svf { float a1, a2, a3, k; };
IN Svf svf(float f, float Q) { f = cl(f, 20, SR * .45f) * ISR * .5f; float g = sn(f) / sn(f + .25f), k = 1 / Q, a = 1 / (1 + g * (g + k)); return {a, g * a, g * g * a, k}; }
IN float sv(const Svf &f, float x, float &i1, float &i2, int t) { float v3 = x - i2, v1 = f.a1 * i1 + f.a2 * v3, v2 = i2 + f.a2 * i1 + f.a3 * v3; i1 = 2 * v1 - i1 + 1e-20f; i2 = 2 * v2 - i2; return t == 0 ? v2 : t == 1 ? v1 * f.k : x - f.k * v1 - v2; }

// mira 5 ms adelante (m) para que los golpes no se pasen antes de que actúe
static void comp(float *L, float *R, float *s, float *m, u32 &w, float thr, float ratio, float knee, float att, float rel, float out) {
  float sl = 1 / ratio - 1, full = -thr, gr0 = full > knee * .5f ? sl * full : sl * (full + knee * .5f) * (full + knee * .5f) / (2 * knee), mk = db(-gr0 * .6f) * out;
  const int la = .005f * SR; float ka = 1 - ex(-ISR / (att * .5f)), kr = 1 - ex(-ISR / rel);
  for (int i = 0; i < B; i++) {
    float x = mx(ab(L[i]), ab(R[i])), g = 0;
    if (x > 1e-4f) { float d = lg2(x) * 6.0206f - thr; g = d <= -knee * .5f ? 0 : d >= knee * .5f ? sl * d : sl * (d + knee * .5f) * (d + knee * .5f) / (2 * knee); }
    s[0] += (g - s[0]) * (g < s[0] ? ka : kr); float k = db(s[0]) * mk; m[w & 511] = L[i]; m[512 + (w & 511)] = R[i]; u32 q = (w - la) & 511; L[i] = m[q] * k; R[i] = m[512 + q] * k; w++;
  }
}
// ---------- dinámica ----------
const float OTT_I = 5.2f, OTT_L = 10.3f + 5, OTT_M = 5.7f + 6.5f, OTT_H = 10.3f + 4; // multibanda: empuje de entrada y ganancia de salida por banda, en dB
// historial para la pantalla: entrada, salida y ganancia cada 4 bloques; y nivel y ganancia por banda
static float hs[32 * 3], bd[6], hI = 0, hO = 0, hG = 1; static int hW = 0, hC = 0;
EX float *histP() { return hs; } EX int histW() { return hW; } EX float *bandP() { return bd; }
static void hist(float in, float out, float g) { hI = mx(hI, in); hO = mx(hO, out); hG = mn(hG, g); if (++hC < 4) return; float *h = hs + (hW & 31) * 3; h[0] = hI; h[1] = hO; h[2] = hG; hW++; hC = 0; hI = hO = 0; hG = 1; }
IN float peak2(const float *L, const float *R, int n) { float p = 0; for (int i = 0; i < n; i++) p = mx(p, mx(ab(L[i]), ab(R[i]))); return p; }
// Limitador con anticipación de 64 muestras. Mira también los picos entre muestras. Atraso total: 69 muestras.
// Z: 0 audio izq, 256 der, 512 cola de mínimos (valor), 640 (posición), 768 promedio, 840 últimas 12 muestras, 870 estados
static float limit(float *L, float *R, float *Z, u32 w, float g0, float g1, float ce, float rel, int st) {
  float *a = Z, *b = Z + 256, *dv = Z + 512, *av = Z + 768, *s = Z + 870; int *di = (int *)(Z + 640), *q = (int *)(Z + 880); double &sum = *(double *)(Z + 884);
  if (q[2] != 1) { q[0] = q[1] = 0; q[2] = 1; for (int i = 0; i < LW; i++) av[i] = 1; sum = LW; s[0] = s[1] = 1; }
  static HL float xl[B + 12], xr[B + 12]; for (int i = 0; i < 12; i++) { xl[i] = Z[840 + i]; xr[i] = Z[852 + i]; }
  float dg = (g1 - g0) / B; for (int i = 0; i < B; i++) { float g = g0 + dg * i; xl[12 + i] = L[i] * g; xr[12 + i] = R[i] * g; }
  bool hot = peak2(xl, xr, B + 12) > ce * .5f; static HL float pk[B]; for (int i = 0; i < B; i++) pk[i] = mx(ab(xl[i + 6]), ab(xr[i + 6]));
  if (hot) for (int p = 1; p < 4; p++) for (int i = 0; i < B; i++) { float u = 0, v = 0; for (int k = 0; k < 12; k++) { u += os[p][k] * xl[12 + i - k]; v += os[p][k] * xr[12 + i - k]; } pk[i] = mx(pk[i], mx(ab(u), ab(v))); }
  float kr = 1 - ex(-ISR / (rel * (st == 2 ? .25f : 1))), k2 = 1 - ex(-ISR / .03f), k3 = 1 - ex(-ISR / (rel * 5)), lo = 1, inv = 1.f / LW;
  for (int i = 0; i < B; i++, w++) {
    float x = pk[i] > ce ? ce / pk[i] : 1; int now = (int)w;
    while (q[1] > q[0] && dv[(q[1] - 1) & 127] >= x) q[1]--; dv[q[1] & 127] = x; di[q[1] & 127] = now; q[1]++; if (now - di[q[0] & 127] > LW) q[0]++;
    float t = dv[q[0] & 127]; if (t < s[0]) s[0] = t; else s[0] += (t - s[0]) * kr;
    float o = s[0]; if (!st) { s[1] += (o - s[1]) * (o < s[1] ? k2 : k3); o = mn(o, s[1]); }
    float &old = av[w & (LW - 1)]; sum += (double)o - old; old = o; float g = (float)sum * inv; lo = mn(lo, g);
    a[w & 255] = xl[12 + i]; b[w & 255] = xr[12 + i]; u32 d = (w - 69) & 255; L[i] = a[d] * g; R[i] = b[d] * g;
  }
  if (q[0] > 1 << 20) { q[0] -= 1 << 20; q[1] -= 1 << 20; }
  for (int i = 0; i < 12; i++) { Z[840 + i] = xl[B + i]; Z[852 + i] = xr[B + i]; }
  return lo;
}
// recorte: recto hasta 1-k, luego una curva hasta el tope
IN float clipf(float x, float a, float q) { float v = ab(x), d = mx(v - a, 0), y = v >= 2 - a ? 1 : v - d * d * q; return x < 0 ? -y : y; }
static const int RL[8] = {1187, 1423, 1601, 1867, 2053, 2251, 2399, 2617}, RA[4] = {142, 379, 107, 277};
static void fx(Fx &f, float *L, float *R) {
#ifdef PULSO_VST
  if (f.type == VSTF) { if (vst_.efecto) vst_.efecto((int)f.m[0], L, R, vx); return; }
#endif
  for (int k = 0; k < 4; k++) f.q[k] += (f.p[k] - f.q[k]) * .16f;
  float *p = f.q, *s = f.s; u32 w = f.w;
  switch (f.type) {
    case DUCK: { // valores: fuerza, largo, espera, curva, división en pasos, banda, canal que dispara (-1 el ritmo, -2 nadie), es audio,
      // número de puntos (0: curva fija de espera y curva), destino (0 volumen, 1 filtro, 2 paneo), fase, resonancia y luego x, y, tensión de cada punto
      float *P = f.m, *Z = P + 60; int src = (int)P[6], n = (int)P[8], tg = (int)P[9]; float rest = tg == 2 ? .5f : 1;
      if (!s[7]) { s[7] = 1; s[0] = rest; for (int i = 0; i < 36; i++) Z[i] = 0; }
      float dv = mx(1, P[4]), ln = cl(P[1], .02f, 1), k = 1 - ex(-ISR / .001f), g = s[0], ph = 9; bool sp = P[5] < 14; if (src >= 0 && P[7] > 0) __atomic_store_n(&C[src].det, 1, __ATOMIC_RELAXED);
      auto pw = [](float u, float e) { return u <= 0 ? 0.f : ex2(lg2(u) * e); };
      float a1 = 0, a2 = 0, a3 = 0, kq = tg == 1 ? 1.42f * ex2(-4 * cl(P[11], 0, 1)) : 1.41421356f;
      auto co = [&](float w0) { float t = sn(w0) / sn(w0 + .25f); a1 = 1 / (1 + t * (t + kq)); a2 = t * a1; a3 = t * a2; };
      auto sv = [&](float in, float *q, float *x) { float w = in - q[1], u = a1 * q[0] + a2 * w, lo = q[1] + a2 * q[0] + a3 * w; q[0] = 2 * u - q[0] + 1e-20f; q[1] = 2 * lo - q[1]; x[0] = lo; x[1] = in - kq * u - lo; };
      if (!tg && sp) co(mn(ex2(P[5]), 18000) * ISR * .5f);
      for (int o = 0; o < B; o += 16) {
        double T = now0 + (o + 16) * (double)ISR; ph = 9;
        if (src == -1) { if (btOn) { double q = ((T - bt.t) / bt.sp + bt.s) / dv + P[10]; ph = (float)(q - __builtin_floor(q)); } }
        else if (src >= 0) { Ch &c = C[src]; double z = T >= c.trg ? c.trg : c.trg0; if (z > -1e8) ph = (float)mn((float)((T - z) / (dv * SPS)), 8.9f); }
        float y = rest, x = ph / ln;
        if (ph < 9) {
          if (n > 1) {
            float *q = P + 12; y = q[n * 3 - 2];
            if (x < 1) { int i = 0; while (i < n - 2 && x >= q[i * 3 + 3]) i++; q += i * 3; float d = q[3] - q[0], u = d > 1e-5f ? cl((x - q[0]) / d, 0, 1) : 1, c = q[2]; if (c > 0) u = 1 - pw(1 - u, 1 + c * 5); else if (c < 0) u = pw(u, 1 - c * 5); y = q[1] + (q[4] - q[1]) * u; }
          } else if (x < 1) { float u = x <= P[2] ? 0 : (x - P[2]) / (1 - P[2]); y = pw(u * u * (3 - 2 * u), P[3]); } else y = 1;
          y = tg == 2 ? .5f + (y - .5f) * P[0] : 1 - P[0] * (1 - y);
        }
        if (tg == 1) { // pasa bajos: la curva recorre de 40 Hz a 18 kHz; abierto del todo no toca el sonido
          float e = g + (y - g) * .3f, dry = cl((e - .97f) * 33.4f, 0, 1); co(mn(40 * ex2(8.814f * e), SR * .45f) * ISR * .5f);
          for (int j = o; j < o + 16; j++) { float v[2]; g += (y - g) * k; sv(L[j], Z, v); L[j] = v[0] + (L[j] - v[0]) * dry; sv(R[j], Z + 2, v); R[j] = v[0] + (R[j] - v[0]) * dry; }
        } else if (tg == 2) for (int j = o; j < o + 16; j++) { g += (y - g) * k; float p = g * 2 - 1; if (p > 0) L[j] *= 1 - p; else R[j] *= 1 + p; }
        else for (int j = o; j < o + 16; j++) {
          g += (y - g) * k; if (!sp) { L[j] *= g; R[j] *= g; continue; }
          // cruce de 24 dB por octava que suma plano: solo baja lo que está bajo el corte
          for (int c = 0; c < 2; c++) { float &v = c ? R[j] : L[j], *z = Z + c * 6, x[2]; sv(v, z, x); float lo = x[0], hi = x[1]; sv(lo, z + 2, x); lo = x[0]; sv(hi, z + 4, x); v = lo * g + x[1]; }
        }
      }
      s[0] = g; if (vis) { dkPh = ph; dkG = g; } break;
    }
    case LIM: { // ganancia dB, techo dB, soltar, estilo
      float *P = f.m, *Z = P + 96, g1 = db(P[0]), g0 = s[7] ? s[0] : g1, ce = db(P[1]); s[7] = 1; s[0] = g1; float in = vis ? peak2(L, R, B) * g1 : 0;
      float g = limit(L, R, Z, w, g0, g1, ce, mx(P[2], .003f), (int)P[3]); w += B; if (vis) hist(in, peak2(L, R, B), g); break;
    }
    case CPX: { // umbral, ratio, rodilla, ataque, soltar, ganancia, techo, mezcla, canal que dispara (-1 él mismo, -2 nadie)
      float *P = f.m, *Z = P + 96, sl = 1 / mx(P[1], 1) - 1, kn = mx(P[2], .01f), ka = 1 - ex(-8 * ISR / mx(P[3], .0001f)), kr = 1 - ex(-8 * ISR / mx(P[4], .001f)), mk = db(P[5]), x = P[7], g = s[1], lo = 1; int src = (int)P[8]; if (!s[7]) { s[7] = 1; g = mk; }
      if (src >= 0) __atomic_store_n(&C[src].scn, 1, __ATOMIC_RELAXED); float in = vis ? peak2(L, R, B) : 0;
      for (int o = 0; o < B; o += 8) {
        float v = src == -1 ? peak2(L + o, R + o, 8) : src >= 0 ? C[src].sc[o >> 3] : 0, t = 0; if (v > 1e-5f) { float d = lg2(v) * 6.0206f - P[0]; t = d <= -kn * .5f ? 0 : d >= kn * .5f ? sl * d : sl * (d + kn * .5f) * (d + kn * .5f) / (2 * kn); }
        s[0] += (t - s[0]) * (t < s[0] ? ka : kr); float r = db(s[0]), n = r * mk, h = (n - g) / 8; lo = mn(lo, r); for (int j = o; j < o + 8; j++) { g += h; float y = 1 - x + x * g; L[j] *= y; R[j] *= y; } g = n;
      }
      s[1] = g; if (ab(s[0]) < 1e-6f) s[0] = 0; float q = limit(L, R, Z, w, 1, 1, P[6] >= 5.99f ? 1e6f : db(P[6]), .08f, 1); w += B; if (vis) hist(in, peak2(L, R, B), lo * q); break;
    }
    case OTT: { // fuerza, tiempo, entrada, salida, subir, bajar, graves, medios, agudos
      float *P = f.m, *Z = P + 96, *E = Z + 40, *G = Z + 44, *W = Z + 48, *U = Z + 52; static const float TH[3] = {-33.8f, -30.3f, -35.5f}, TL[3] = {-40.8f, -41.8f, -40.8f}, AT[3] = {.048f, .022f, .0135f}, RM[3] = {.02f, .008f, .004f}, RE[3] = {.28f, .28f, .13f}, BG[3] = {OTT_L, OTT_M, OTT_H}, RD[3] = {.985f, .985f, 1};
      if (!s[7]) { s[7] = 1; for (int b = 0; b < 3; b++) { E[b] = -90; G[b] = 1; W[b] = U[b] = 0; } s[0] = 1; s[1] = 1; }
      float c1[3], c2[3]; const float kq = 1.41421356f; auto co = [&](float hz, float *c) { float w0 = hz * ISR * .5f, t = sn(w0) / sn(w0 + .25f); c[0] = 1 / (1 + t * (t + kq)); c[1] = t * c[0]; c[2] = t * c[1]; }; co(90, c1); co(2500, c2);
      auto sv = [&](float in, float *q, const float *c, float *x) { float w = in - q[1], u = c[0] * q[0] + c[1] * w, lo = q[1] + c[1] * q[0] + c[2] * w; q[0] = 2 * u - q[0] + 1e-20f; q[1] = 2 * lo - q[1]; x[0] = lo; x[1] = in - kq * u - lo; };
      float D = P[0], gi = db(P[2]), go = db(P[3]), tm = mx(P[1], .05f), in = vis ? peak2(L, R, B) : 0;
      for (int o = 0; o < B; o += 16) {
        float y[3][2][16];
        for (int c = 0; c < 2; c++) { float *v = c ? R : L, *z = Z + c * 20; for (int j = 0; j < 16; j++) {
          float x[2], h; s[c] += (gi - s[c]) * .002f; sv(v[o + j] * s[c], z, c1, x); h = x[1]; sv(x[0], z + 2, c1, x); float l = x[0]; sv(h, z + 4, c1, x); h = x[1];
          sv(l, z + 6, c2, x); l = 2 * (x[0] + x[1]) - l; /* paso todo: iguala la fase con las otras dos bandas */ y[0][c][j] = l; sv(h, z + 8, c2, x); h = x[1]; sv(x[0], z + 10, c2, x); y[1][c][j] = x[0]; sv(h, z + 12, c2, x); y[2][c][j] = x[1]; } }
        for (int j = 0; j < 16; j++) L[o + j] = R[o + j] = 0;
        for (int b = 0; b < 3; b++) {
          // nivel medio de la banda, ya empujada. La subida de lo suave se suelta rápido cuando llega un golpe, para que no salte
          float v = 0; for (int j = 0; j < 16; j++) v += y[b][0][j] * y[b][0][j] + y[b][1][j] * y[b][1][j]; W[b] += (v * .03125f - W[b]) * (1 - ex(-16 * ISR / RM[b])) + 1e-20f;
          float d = W[b] > 1e-10f ? lg2(W[b]) * 3.0103f + OTT_I : -95, k = 1 - ex(-16 * ISR / ((d > E[b] ? AT[b] : RE[b]) * tm)); E[b] += (d - E[b]) * k;
          auto kn = [](float x) { return x <= -3 ? 0.f : x >= 3 ? x : (x + 3) * (x + 3) * (1 / 12.f); };
          float e = E[b], q = -kn(e - TH[b]) * RD[b] * P[5], ut = mn(kn(TL[b] - e) * .76f, 30) * cl((e + 80) * .08f, 0, 1), ud = mn(kn(TL[b] - d) * .76f, 30); if (ud < ut && ud < U[b]) ut = ud; U[b] += (ut - U[b]) * (ut < U[b] ? 1 - ex(-16 * ISR / .004f) : k); q += U[b] * P[4];
          float g1 = db(D * (q + OTT_I + BG[b]) + P[6 + b]) * go, h = (g1 - G[b]) / 16, g = G[b]; for (int j = 0; j < 16; j++) { g += h; L[o + j] += y[b][0][j] * g; R[o + j] += y[b][1][j] * g; } G[b] = g1;
          if (vis) { bd[b] = e - OTT_I; bd[3 + b] = D * (q + OTT_I + BG[b]) + P[6 + b]; }
        }
      }
      if (vis) hist(in, peak2(L, R, B), 1); break;
    }
    case CLIP: { // umbral dB, entrada dB, suavidad, salida dB, mezcla. Trabaja a 4 veces la frecuencia. Atraso: 12 muestras
      float *P = f.m, *Z = P + 96, T = db(P[0]), g1 = db(P[1]) / T, g0 = s[7] ? s[0] : g1, a = 1 - cl(P[2], 0, 1) * .98f, q = 1 / (4 * mx(1 - a, 1e-4f)), o1 = T * db(P[3]), x1 = P[4], o0 = s[7] ? s[1] : o1, x0 = s[7] ? s[2] : x1; s[7] = 1; s[0] = g1; s[1] = o1; s[2] = x1; float in = vis ? peak2(L, R, B) * g1 : 0, ou = 0;
      static HL float u[B + 12], y[4 * B + 48];
      for (int c = 0; c < 2; c++) { float *v = c ? R : L, *z = Z + c * 80; for (int i = 0; i < 12; i++) u[i] = z[i]; for (int i = 0; i < 48; i++) y[i] = z[12 + i];
        for (int i = 0; i < B; i++) u[12 + i] = v[i]; for (int i = 0; i < B; i++) { float g = (g0 + (g1 - g0) * i / B); float *h = y + 48 + i * 4; h[0] = clipf(u[6 + i] * g, a, q); for (int p = 1; p < 4; p++) { float t = 0; for (int k = 0; k < 12; k++) t += os[p][k] * u[12 + i - k]; h[p] = clipf(t * g, a, q); } }
        for (int i = 0; i < B; i++) { float t = y[48 + i * 4 - 24] * os[0][6]; for (int p = 1; p < 4; p++) { float k_ = 0; const float *h = y + 48 + i * 4 - p; for (int k = 0; k < 12; k++) k_ += os[p][k] * h[-4 * k]; t += k_; } t = cl(t * .25f, -1, 1); ou = mx(ou, ab(t)); float e = i / (float)B, x = x0 + (x1 - x0) * e; v[i] = u[i] * (1 - x) + t * x * (o0 + (o1 - o0) * e); }
        for (int i = 0; i < 12; i++) z[i] = u[B + i]; for (int i = 0; i < 48; i++) z[12 + i] = y[4 * B + i];
      }
      if (vis) hist(in * T, ou * T, in > 1 ? 1 / in : 1); break;
    }
    case REV: {
      float g[8], K = SR / 44100, T = .4f + p[1] * 2.6f, wet = p[0] * .46f; int l[8], a[4];
      for (int i = 0; i < 8; i++) { l[i] = RL[i] * K; g[i] = ex2(-9.965784f * l[i] / (T * SR)); }
      for (int i = 0; i < 4; i++) a[i] = RA[i] * K;
      float *ap = f.m + RVN * 8;
      for (int i = 0; i < B; i++, w++) {
        float v = (L[i] + R[i]) * .5f + 1e-20f, x[8], S = 0;
        for (int j = 0; j < 4; j++) { float *b = ap + j * 2048, d = b[(w - a[j]) & 2047], u = v - d * .62f; b[w & 2047] = u; v = d + u * .62f; }
        for (int j = 0; j < 8; j++) { float d = f.m[j * RVN + ((w - l[j]) & (RVN - 1))]; s[j] += .6f * (d - s[j]); x[j] = s[j] * g[j]; S += x[j]; }
        S *= .25f; for (int j = 0; j < 8; j++) f.m[j * RVN + (w & (RVN - 1))] = v + x[j] - S;
        L[i] += (x[0] - x[2] + x[4] - x[6]) * wet; R[i] += (x[1] - x[3] + x[5] - x[7]) * wet;
      }
    } break;
    case DLY: {
      float t1 = cl(SPS * f.p[2], .01f, 1.9f) * SR, k = 1 - ex(-2 * PI * 3200 * ISR), t = f.t1 ? f.t1 : t1; float *a = f.m, *b = f.m + DL;
      for (int i = 0; i < B; i++, w++) {
        t += (t1 - t) * .0004f; int n = (int)t; float r = t - n; u32 q = w - n;
        float x = a[q & (DL - 1)] * (1 - r) + a[(q - 1) & (DL - 1)] * r, y = b[q & (DL - 1)] * (1 - r) + b[(q - 1) & (DL - 1)] * r;
        s[0] += (x - s[0]) * k; s[1] += (y - s[1]) * k;
        a[w & (DL - 1)] = L[i] + s[0] * p[1] + 1e-20f; b[w & (DL - 1)] = R[i] + s[1] * p[1] + 1e-20f; L[i] += s[0] * p[0]; R[i] += s[1] * p[0];
      }
      f.t1 = t;
    } break;
    case PEQ: peq(f.m, L, R); break;
    case TUNE: tune(f.m, L, R); break;
    case GEQ: geq(f.m, L, R); break;
    case NIV: { // volumen (1 = 0 dB, al cubo), balance, ancho, graves en mono (Hz, 0 = no)
      float v = p[0], g = v * v * v, b = cl(p[1], -1, 1), t0 = g * mn(1, 1 - b), t1 = g * mn(1, 1 + b), t2 = mx(p[2], 0), hz = f.p[3]; if (!s[7]) { s[7] = 1; s[0] = t0; s[1] = t1; s[2] = t2; }
      // se mueve muestra a muestra, así una automatización no hace clics
      float a = s[0], c = s[1], d = s[2], da = (t0 - a) / B, dc = (t1 - c) / B, dd = (t2 - d) / B; bool mb = hz > 1; Svf q; if (mb) q = svf(hz, .707f);
      for (int i = 0; i < B; i++) { a += da; c += dc; d += dd; float M_ = (L[i] + R[i]) * .5f, S_ = (L[i] - R[i]) * .5f * d; if (mb) S_ = sv(q, S_, s[3], s[4], 2); L[i] = (M_ + S_) * a; R[i] = (M_ - S_) * c; }
      s[0] = t0; s[1] = t1; s[2] = t2;
    } break;
    case FIL: { int t = (int)f.p[0]; Svf q = svf(ex2(p[1]), db(p[2])); for (int i = 0; i < B; i++) { L[i] = sv(q, L[i], s[0], s[1], t); R[i] = sv(q, R[i], s[2], s[3], t); } } break;
    case CMP: comp(L, R, s, f.m, w, -4 - 32 * p[0], 1.5f + 8 * p[0], 30, .006f, .15f, p[1]); break;
    case DST: {
      float n = 1 + p[0] * p[0] * 40, o = .87f * (1 - .55f * p[0]) / th(n), k = 1 - ex(-2 * PI * 7000 * ISR); float *c[2] = {L, R};
      for (int h = 0; h < 2; h++) { float z = s[h], y = s[2 + h]; for (int i = 0; i < B; i++) { float x = c[h][i], d = (th((x + z) * .5f * n) + th(x * n)) * .5f * o; z = x; y += (d - y) * k; c[h][i] = x * (1 - p[1]) + y * p[1]; } s[h] = z; s[2 + h] = y + 1e-20f; }
    } break;
    case CHO: {
      float *a = f.m, *b = f.m + 8192, dp = p[1] * ISR, am = (.001f + .005f * p[0]) * SR, wt_ = p[0] * .9f;
      for (int i = 0; i < B; i++, w++) {
        a[w & 8191] = L[i]; b[w & 8191] = R[i]; s[0] += dp; if (s[0] > 1) s[0] -= 1;
        float t = .018f * SR + am * sn(s[0]), u = .018f * SR + am * sn(s[0] + .25f); int n = (int)t, m = (int)u; float r = t - n, q = u - m;
        L[i] += (a[(w - n) & 8191] * (1 - r) + a[(w - n - 1) & 8191] * r) * wt_; R[i] += (b[(w - m) & 8191] * (1 - q) + b[(w - m - 1) & 8191] * q) * wt_;
      }
    } break;
  }
  f.w = w;
}

// ---------- voces ----------
#ifdef PULSO_VST
#define SUELTA(v) if ((v).k == VSN) vOff(v, 0)
#else
#define SUELTA(v)
#endif
static int vtope = VN; EX void vTope(int n) { vtope = n; }
// los plugins, el metrónomo y los audios largos no cuentan: soltarlos no ayuda o se notaría
IN bool sol(const V &v) { return v.k && v.k != VSN && v.k != CLP && v.k != CLK; }
static int vivas() { int n = 0; for (V &v : vs) n += sol(v) && !v.bye; return n; }
EX void sueltaV(int n) { while (n-- > 0) { V *b = 0; float bs = 1e30f; for (V &v : vs) if (sol(v) && !v.bye) { float s = v.age + (v.rel ? -1e9f : 0); if (s < bs) { bs = s; b = &v; } } if (!b) return; b->bye = 1; b->tv = .012f; } }
static V *take() { V *b = vs; float bs = 1e30f; if (vtope < nv && vivas() >= vtope) sueltaV(1); for (V &v : vs) { if (!v.k) return &v; float s = v.age + (v.rel || v.bye ? -1e9f : 0); if (s < bs) { bs = s; b = &v; } } SUELTA(*b); return b; }
static float mv_[10]; // 0 a 5: lo que mueve la modulación; 6 a 9: nivel de cada oscilador
struct Med { float a[16], p[4]; bool on; void ini(bool q) { on = q; p[0] = p[1] = p[2] = p[3] = 0; } void de(const float *L, int m) { if (on) for (int i = 0; i < m; i++) a[i] = L[i]; } void al(const float *L, int m, int k, float g) { if (on) { float x = 0; for (int i = 0; i < m; i++) x = mx(x, ab(L[i] - a[i])); p[k] = mx(p[k], x * g); } } void fin(float e) { if (on) for (int k = 0; k < 4; k++) mv_[6 + k] = mx(mv_[6 + k], p[k] * e * 1.818f); } };
// ---------- Prisma: 4 osciladores, 2 filtros, 2 envolventes, 2 LFO y 4 rutas de modulación ----------
// Q: por oscilador [modo, onda, carácter, semitonos, voces, desafinado, nivel, ancho]; lo demás, en el orden de PQ() en la app.
// Lo apagado no se calcula, y si el sonido es mono se filtra una sola vez.
enum { F1 = 32, C1, R1, F2, C2, R2, RT, DV, A1, D1, S1, RL1, A2, D2, S2, RL2, EC, KT, L1, SH1, L2, SH2, MXS, PMONO = 66, PGL, PV, MW, MC, MM };
struct W { u32 ph[36], pr[36]; float e2, lf2, h1, h2, rn, ns, gl, gr, dl, dr, f1[32], f2[32]; int st2, on; u32 cw; };
static W ws[VN]; static float comb_[VN][2][1024];
IN float s01(u32 p) { u32 q = p >> 21; return sinT[q] + (sinT[q + 1] - sinT[q]) * ((p & 0x1fffff) * 4.76837e-7f); }
IN float tb(const float *t, u32 p) { u32 q = p >> 21; return t[q] + (t[q + 1] - t[q]) * ((p & 0x1fffff) * 4.76837e-7f); }
static float shape(float p, int s, float h) { return s == 0 ? sn(p) : s == 1 ? 1 - 2 * p : s == 2 ? (p < .5f ? 1 : -1) : s == 3 ? 4 * ab(p - .5f) - 1 : h; }
static const float *wav(int w, float f) { if (!w) return sinT; int m = (int)__builtin_ceilf(lg2(2050 * f * ISR)); m = m < 0 ? 0 : m > 10 ? 10 : m; return wt[w == 1 ? 2 : w - 2][m]; } // seno, triángulo, sierra, cuadrada
static void priStart(V &v, Ch &c, float n) {
  W &w = ws[&v - vs]; for (u32 i = 0; i < sizeof(W) / 4; i++) ((int *)&w)[i] = 0; float *Q = c.Q;
  for (int i = 0; i < 36; i++) { w.ph[i] = Q[(i / 9) * 8 + 4] > 1 ? U32((i + 1) * 1640531527u) : 0; } w.h1 = rnd(); w.h2 = rnd(); w.rn = rnd();
  for (int k = 0; k < 2; k++) if (((int)Q[k ? F2 : F1] == 5 || (int)Q[k ? F2 : F1] == 16)) for (float &x : comb_[&v - vs][k]) x = 0;
  v.gl = c.last >= 0 && Q[PGL] > 0 ? c.last - n : 0; c.last = n; if (Q[PMONO] > 0) for (V &o : vs) if (&o != &v && o.k == PRI && o.ch == v.ch) { o.bye = 1; o.tv = .01f; }
}
// Filtros con carácter. va: segundo ajuste (cuerpo, tamaño, separación o realimentación). z: 16 valores por lado
static void pfx(int t, float f, float res, float *__restrict x, int m, float *__restrict z, float *cb, u32 cw, float va) {
  if (t < 10) { // escalera de 4 polos con saturación dentro: 12, 18, 24 dB y ácido
    float g = sn(mn(f, SR * .45f) * ISR * .5f); g /= sn(mn(f, SR * .45f) * ISR * .5f + .25f); float b = 1 / (1 + g), G = g * b, G2 = G * G, k = t == 9 ? res * 4.7f * f / (f + 60) : res * 4.1f, dv = t == 9 ? 1.5f + va * 7 : 1 + va * 5, id = 1 / __builtin_sqrtf(dv), in = 1 + k * (t == 9 ? .25f : .45f), dn = 1 / (1 + k * G2 * G2), o = 1 + res * .15f, c3 = b * G2 * G, c2 = b * G2, c1 = b * G, z0 = z[0], z1 = z[1], z2 = z[2], z3 = z[3], w1 = t == 6, w2 = t == 7 ? 1 : t == 9 ? .6f : 0, w3 = t == 8 ? 1 : t == 9 ? .7f : 0; id *= t == 9 ? 1.1f : 1; w1 *= o; w2 *= o; w3 *= o; // el estado va en variables y el tipo se decide una vez
    for (int i = 0; i < m; i++) {
      float S = c3 * z0 + c2 * z1 + c1 * z2 + b * z3, u = (x[i] * in - k * S) * dn; u = th(u * dv) * id;
      float v = (u - z0) * G, a = v + z0; z0 = a + v; v = (a - z1) * G; float y1 = v + z1; z1 = y1 + v; v = (y1 - z2) * G; float y2 = v + z2; z2 = y2 + v; v = (y2 - z3) * G; float y3 = v + z3; z3 = y3 + v;
      x[i] = y1 * w1 + y2 * w2 + y3 * w3;
    } z[0] = z0 + 1e-20f; z[1] = z1 + 1e-20f; z[2] = z2 + 1e-20f; z[3] = z3 + 1e-20f; return;
  }
  if (t == 10) { Svf a = svf(f, .7f * ex2(res * 4)); float dv = 1.5f + va * 8, id = 1.15f / __builtin_sqrtf(dv); for (int i = 0; i < m; i++) { float v3 = x[i] * dv - z[1], v1 = a.a1 * z[0] + a.a2 * v3, v2 = z[1] + a.a2 * z[0] + a.a3 * v3; z[0] = th(2 * v1 - z[0]) + 1e-20f; z[1] = 2 * v2 - z[1]; x[i] = th(v2 + v1 * a.k * .3f) * id; } return; } // la resonancia se satura sola
  if (t == 11 || t == 12) { int k = t == 11 ? 2 : 1; Svf a = svf(f, .6f * ex2(res * 4.4f)); float g = 1 - .35f * res; for (int i = 0; i < m; i++) x[i] = sv(a, x[i], z[0], z[1], k) * g; a = svf(f, t == 11 ? .62f : .6f * ex2(res * 3)); for (int i = 0; i < m; i++) x[i] = sv(a, x[i], z[2], z[3], k); if (t == 12) for (int i = 0; i < m; i++) x[i] *= 1.25f; return; }
  if (t == 13 || t == 14) { Svf a = svf(f, t == 13 ? .5f * ex2(res * 3) : 1.5f * ex2(res * 2.5f)); float A = t == 13 ? -1 : res * 5 + 1; for (int i = 0; i < m; i++) { float in = x[i]; x[i] = in + sv(a, in, z[0], z[1], 1) * A; } if (t == 14) for (int i = 0; i < m; i++) x[i] *= 1 - res * .35f; return; }
  if (t == 15) { // phaser: 6 pasos; va los separa
    float a[6]; for (int j = 0; j < 6; j++) { float w = cl(f * ex2((j - 2.5f) * va * .9f), 20, SR * .45f) * ISR * .5f, g = sn(w) / sn(w + .25f); a[j] = (g - 1) / (g + 1); } float fb = res * .88f, o = 1 - res * .35f;
    float q[6], la = z[12]; for (int j = 0; j < 6; j++) q[j] = z[j * 2]; o *= .6f; for (int i = 0; i < m; i++) { float in = x[i], v = in + la * fb; for (int j = 0; j < 6; j++) { float y = a[j] * v + q[j]; q[j] = v - a[j] * y; v = y; } la = th(v); x[i] = (in + v) * o; } z[12] = la; for (int j = 0; j < 6; j++) z[j * 2] = q[j] + 1e-20f; return;
  }
  if (t == 16) { // flanger: retardo que sigue al corte; va por encima de la mitad invierte la vuelta
    float d = cl(SR / f, 2, 500); if (z[0] == 0) z[0] = d; float h = (d - z[0]) / m, fb = res * .9f * (va < .5f ? 1 : -1), dl = z[0], o = 1 - res * .4f; for (int i = 0; i < m; i++) { dl += h; u32 p = cw + i; int n = (int)dl; float k = dl - n, y = cb[(p - n) & 511] * (1 - k) + cb[(p - n - 1) & 511] * k; cb[p & 511] = x[i] + th(y * fb); x[i] = (x[i] + (va < .5f ? y : -y)) * .75f * o; } z[0] = dl; return;
  }
  if (t == 17) { // formante: el corte recorre u, o, a, e, i; va cambia el tamaño de la boca
    static const float V[5][3] = {{320, 800, 2240}, {480, 850, 2500}, {730, 1150, 2600}, {500, 1900, 2600}, {280, 2300, 3000}}; float p = cl((lg2(f) - 6) * .5f, 0, 3.999f), sz = ex2(va * 1.4f - .7f); int j = (int)p; p -= j; float y[16] = {0}; static const float G[3] = {1, .75f, .45f};
    for (int k = 0; k < 3; k++) { Svf a = svf((V[j][k] + (V[j + 1][k] - V[j][k]) * p) * sz, 3 * ex2(res * 2.6f)); for (int i = 0; i < m; i++) y[i] += sv(a, x[i], z[k * 2], z[k * 2 + 1], 1) * G[k]; } float g = 1.7f + res * 1.5f; for (int i = 0; i < m; i++) x[i] = y[i] * g + x[i] * .06f; return;
  }
  if (t == 18) { static const float q[4] = {.51f, .6f, .9f, 2.56f}; for (int k = 0; k < 4; k++) { Svf a = svf(f, q[k] * (k == 3 ? ex2(res * 2.6f) : 1)); float a1 = z[k * 2], a2 = z[k * 2 + 1]; for (int i = 0; i < m; i++) x[i] = sv(a, x[i], a1, a2, 0); z[k * 2] = a1; z[k * 2 + 1] = a2; } } // LP de 48 dB, muy limpio
}
// t: 1 LP12, 2 LP24, 3 paso banda, 4 HP, 5 peine; del 6 en adelante, los de arriba
static void pf(int t, float f, float res, float *L, float *R, int m, int st, float *z, float *cb, u32 cw, float va = .3f) {
  if (t > 5) { pfx(t, f, res, L, m, z, cb, cw, va); if (st) pfx(t, f, res, R, m, z + 16, cb + 512, cw, va); return; }
  if (t == 5) { int d = (int)cl(SR / f, 2, 1000); float g = res * .97f, o = 1 - g * .45f; for (int i = 0; i < m; i++) { u32 p = (cw + i) & 1023; float x = ((st ? (L[i] + R[i]) * .5f : L[i]) + cb[(p - d) & 1023] * g); z[0] += (x - z[0]) * .7f; cb[p] = z[0]; L[i] = (L[i] + cb[(p - d) & 1023] * g) * o; if (st) R[i] = (R[i] - cb[(p - d) & 1023] * g * .6f) * o; } return; }
  float q = .6f * ex2(res * 5.2f); Svf a = svf(f, t == 2 ? mx(.6f, q * .8f) : q); int k = t < 3 ? 0 : t == 3 ? 1 : 2; float g = 1 - .35f * res;
  for (int i = 0; i < m; i++) L[i] = sv(a, L[i], z[0], z[1], k) * g; if (st) for (int i = 0; i < m; i++) R[i] = sv(a, R[i], z[2], z[3], k) * g;
  if (t == 2) { a = svf(f, .62f); for (int i = 0; i < m; i++) L[i] = sv(a, L[i], z[4], z[5], 0); if (st) for (int i = 0; i < m; i++) R[i] = sv(a, R[i], z[6], z[7], 0); }
}
static void pri(V &v, int o) {
  Ch &c = C[v.ch]; float *Q = c.Q; int id = &v - vs; W &w = ws[id]; c.used = 1;
  float at = mx(.003f, Q[A1]), pk = v.v * .55f, ra = pk / (at * SR), kd = 1 - ex(-ISR * 3 / Q[D1]), kr = ex(-ISR / mx(.008f, Q[RL1] * .25f)), kb = v.bye ? ex(-ISR / v.tv) : 1;
  float X[7] = {0, 0, 0, 0, v.v, (v.n - 60) / 24, w.rn}, i1 = 16 * ISR / (SPS * Q[L1]), i2 = 16 * ISR / (SPS * Q[L2]); int t1 = (int)Q[F1], t2 = (int)Q[F2];
  bool dc = false, st = false, m2 = Q[EC] != 0; for (int k = 0; k < 4; k++) { dc |= Q[k * 8 + 6] > .003f && (Q[k * 8] == 2 || Q[k * 8] == 4); st |= Q[k * 8 + 6] > .003f && Q[k * 8 + 4] > 1 && Q[k * 8 + 7] > .01f; m2 |= Q[MXS + k * 3] == 1; }
  float n = 1 + 9 * Q[DV], dg = (1 - .5f * Q[DV]) / th(n); bool dr = Q[DV] > .02f, par = Q[RT] > .5f && t1 && t2; Med md_; md_.ini(v.ch == scopeCh && visFx == -2);
  while (o < B) {
    int m = B - o < 16 ? B - o : 16; double T = now0 + o * (double)ISR; float tt = T - v.t, u16 = m / 16.f, D[9] = {0};
    if (m2) { if (T >= v.tr) w.e2 *= ex(-m * ISR * 4 / Q[RL2]); else if (!w.st2) { w.e2 += m * ISR / mx(.002f, Q[A2]); if (w.e2 >= 1) { w.e2 = 1; w.st2 = 1; } } else w.e2 += (Q[S2] - w.e2) * (1 - ex(-m * ISR * 3 / Q[D2])); }
    v.lf += i1 * u16; if (v.lf >= 1) { v.lf -= (int)v.lf; w.h1 = rnd(); } w.lf2 += i2 * u16; if (w.lf2 >= 1) { w.lf2 -= (int)w.lf2; w.h2 = rnd(); }
    X[1] = w.e2; bool l1 = false; for (int k = 0; k < 4; k++) l1 |= Q[MXS + k * 3] == 2 || Q[MXS + k * 3] == 3; if (l1) { X[2] = shape(v.lf, (int)Q[SH1], w.h1); X[3] = shape(w.lf2, (int)Q[SH2], w.h2); }
    for (int k = 0; k < 4; k++) { const float *q = Q + MXS + k * 3; int s = (int)q[0], d = (int)q[1]; if (s && d) D[d] += d == 6 && (s == 2 || s == 3) ? (X[s] - 1) * .5f * ab(q[2]) * mn(1, Q[MM]) : X[s] * (d == 1 ? q[2] * ab(q[2]) * 12 : q[2]) * Q[MM]; }
    float kt = Q[KT] * (v.n - 60) / 12, fa = cl(Q[C1] * ex2(Q[EC] * w.e2 + D[2] * 5 + kt), 30, 18000), fb = cl(ex2(Q[C2] + (D[2] + D[3]) * 5 + kt), 30, 18000);
    float base = 440 * ex2((v.n + v.nd * o - 69 + D[1] + (v.gl ? v.gl * mx(0, 1 - tt / mx(Q[PGL], .001f)) : 0)) / 12), L[16], R[16], y[16]; for (int i = 0; i < 16; i++) L[i] = R[i] = 0;
    for (int k = 0; k < 4; k++) {
      const float *q = Q + k * 8; if (q[6] < .003f) continue; md_.de(L, m); int md = (int)q[0], U = md == 5 ? 1 : (int)q[4]; float ch = cl(q[2] + D[4] + Q[MC], 0, 1), wv = cl(q[1] + D[5] + Q[MW], 0, 1) * 2.999f, lv = q[6] * .7f / __builtin_sqrtf(U), f0 = base * ex2(q[3] / 12);
      if (md == 5) { float a = ch * ch; for (int i = 0; i < m; i++) { float x = rnd(); w.ns += (x - w.ns) * .12f; y[i] = (w.ns * 2.2f * (1 - a) + x * a) * lv; } for (int i = 0; i < m; i++) L[i] += y[i]; if (st) for (int i = 0; i < m; i++) R[i] += y[i]; md_.al(L, m, k, 1.43f); continue; }
      int wi = (int)wv; float fr = wv - wi, ix = ch * ch * 1.2f, rt = md == 2 ? 1 + ch * 7 : 1; const float *ta = wav(wi, f0 * (md == 1 ? 1 + ix * 7 : md == 3 ? 2 : rt)), *tz = fr > .02f ? wav(wi + 1 > 3 ? 3 : wi + 1, f0 * (md == 1 ? 1 + ix * 7 : md == 3 ? 2 : rt)) : ta;
      for (int i = 0; i < U; i++) {
        float x = U > 1 ? 2.f * i / (U - 1) - 1 : 0, f = f0 * ex2((x * q[5] * .5f * mx(0, 1 + D[8] * 2) + (k - 1.5f) * .8f * (U > 1)) / 1200); u32 p = w.ph[k * 9 + i], in = U32(f * ISR * 4294967296.f);
        switch (md) {
          case 1: { float a = ix * 2147483648.f; for (int j = 0; j < m; j++) { u32 z = p + (u32)(int)(s01(p * 2) * a); y[j] = tb(ta, z) * (1 - fr) + tb(tz, z) * fr; p += in; } } break;
          case 2: for (int j = 0; j < m; j++) { float h = p * 2.3283064e-10f, g = h * rt; u32 z = U32((g - (int)g) * 4294967040.f); y[j] = (tb(ta, z) * (1 - fr) + tb(tz, z) * fr) * (1 - h) * 1.35f; p += in; } break;
          case 3: { u32 r = w.pr[k * 9 + i], ir = U32(f * (1 + ch * 5) * ISR * 4294967296.f); for (int j = 0; j < m; j++) { y[j] = (tb(ta, p) * (1 - fr) + tb(tz, p) * fr) * s01(r) * 1.4f; p += in; r += ir; } w.pr[k * 9 + i] = r; } break;
          case 4: { float F = 250 * ex2(ch * 3.6f) / f; for (int j = 0; j < m; j++) { float h = p * 2.3283064e-10f, g = h * F, g2 = g * 2.7f, a = 1 - h; y[j] = (s01(U32((g - (int)g) * 4294967040.f)) + .5f * s01(U32((g2 - (int)g2) * 4294967040.f)) + .35f * tb(ta, p)) * a * a * 1.5f; p += in; } } break;
          default: if (ch > .01f) { for (int j = 0; j < m; j++) { u32 z = p + 1503238553u; y[j] = (tb(ta, p) - ch * tb(ta, z)) * (1 - fr) + (tb(tz, p) - ch * tb(tz, z)) * fr; p += in; } }
            else if (ta == tz) for (int j = 0; j < m; j++) { y[j] = tb(ta, p); p += in; }
            else for (int j = 0; j < m; j++) { y[j] = tb(ta, p) * (1 - fr) + tb(tz, p) * fr; p += in; }
        }
        w.ph[k * 9 + i] = p;
        if (st) { float pn = x * q[7] * (k & 1 ? -1 : 1), a = lv * __builtin_sqrtf(1 - pn), b = lv * __builtin_sqrtf(1 + pn); for (int j = 0; j < m; j++) { L[j] += y[j] * a; R[j] += y[j] * b; } } else for (int j = 0; j < m; j++) L[j] += y[j] * lv;
      }
      md_.al(L, m, k, 1.43f);
    }
    if (dc) { const float a = 90 * ISR; for (int i = 0; i < m; i++) { w.dl += (L[i] - w.dl) * a; L[i] -= w.dl; } if (st) for (int i = 0; i < m; i++) { w.dr += (R[i] - w.dr) * a; R[i] -= w.dr; } } // quita el desplazamiento de Sync y Vocal
    if (par) { float l[16], r_[16]; for (int i = 0; i < m; i++) { l[i] = L[i]; r_[i] = R[i]; } pf(t1, fa, Q[R1], L, R, m, st, w.f1, comb_[id][0], w.cw); pf(t2, fb, Q[R2], l, r_, m, st, w.f2, comb_[id][1], w.cw); for (int i = 0; i < m; i++) { L[i] = (L[i] + l[i]) * .7f; R[i] = (R[i] + r_[i]) * .7f; } }
    else { if (t1) pf(t1, fa, Q[R1], L, R, m, st, w.f1, comb_[id][0], w.cw); if (t2) pf(t2, fb, Q[R2], L, R, m, st, w.f2, comb_[id][1], w.cw); }
    w.cw += m; if (dr) { for (int i = 0; i < m; i++) L[i] = th(L[i] * .8f * n) * dg; if (st) for (int i = 0; i < m; i++) R[i] = th(R[i] * .8f * n) * dg; }
    float vo = mx(0, 1 + D[6]) * Q[PV], pn = cl(D[7], -1, 1), a = vo * mn(1, 1 - pn) * (st ? 1 : .7071f), b = vo * mn(1, 1 + pn) * (st ? 1 : .7071f); if (!w.on) { w.on = 1; w.gl = a; w.gr = b; } float da = (a - w.gl) / m, db_ = (b - w.gr) / m; const float *rr = st ? R : L;
    for (int j = 0; j < m; j++) {
      if (!v.rel && T + j * (double)ISR >= v.tr) v.rel = 1;
      if (v.rel) v.e *= kr; else if (!v.st) { v.e += ra; if (v.e >= pk) { v.e = pk; v.st = 1; } } else v.e += (pk * Q[S1] - v.e) * kd;
      v.kg *= kb; float e = v.e * v.kg; w.gl += da; w.gr += db_; c.L[o + j] += L[j] * e * w.gl; c.R[o + j] += rr[j] * e * w.gr;
    }
    o += m;
  }
  md_.fin(v.e * v.kg); if ((v.rel && v.e < 2e-5f) || v.kg < 1e-4f || (v.st && Q[S1] < .002f && v.e < 2e-5f)) v.k = 0;
}
// ---------- Marea: 2 osciladores de tabla de ondas con deformación, sub, ruido, filtro, 2 envolventes y 2 LFO dibujados ----------
// Q: por oscilador (10) [tabla, posición, deformación, cantidad, semitonos, voces, desafinado, nivel, ancho]; lo demás en el orden de MQ() en la app; 72 y 136: LFO en 64 valores.
// Cada tabla trae 16 ondas y cada onda 11 versiones con menos armónicos, para que los agudos no ensucien.
enum { SBL = 20, SBO, NOL, NOC, MFT, MCU, MRE, MEC, MKT, MDV, MA1, MD1, MS1, MR1, MA2, MD2, MS2, MR2, ML1, MM1, ML2, MM2, MMX, MMO = 60, MGL, MPV, MPW, MPC, MPM, MFV, LU = 72 };
static const int MO[11] = {0, 2048, 4096, 6144, 8192, 9216, 9728, 9984, 10112, 10240, 10368}, MB[11] = {11, 11, 11, 11, 10, 9, 8, 7, 7, 7, 7}, MST = 10496;
static float *mt[64]; EX void wtab(int i, float *p) { mt[i] = p; } EX float *marP() { return mv_; }
struct Tb { const float *a, *b; float fr; int sh, bt; u32 mk; };
IN Tb tbl(int t, float pos, float f) { int m = (int)__builtin_ceilf(lg2(2050 * f * ISR)); m = m < 0 ? 0 : m > 10 ? 10 : m; float x = cl(pos, 0, 1) * 15; int i = (int)x; if (i > 14) i = 14; const float *p = mt[t] + MO[m]; return {p + i * MST, p + (i + 1) * MST, x - i, 32 - MB[m], MB[m], (1u << MB[m]) - 1}; }
// cuatro muestras de una vez: la mayor parte del gasto de un sinte con muchas voces está aquí
typedef float f4 __attribute__((vector_size(16))); typedef u32 u4 __attribute__((vector_size(16)));
typedef float f2 __attribute__((vector_size(8)));
IN f4 par4(const float *a, u4 q, f4 r) { f2 A, B_, C_, D; __builtin_memcpy(&A, a + q[0], 8); __builtin_memcpy(&B_, a + q[1], 8); __builtin_memcpy(&C_, a + q[2], 8); __builtin_memcpy(&D, a + q[3], 8); // cada muestra y la que sigue
  f4 u = __builtin_shufflevector(A, B_, 0, 1, 2, 3), v = __builtin_shufflevector(C_, D, 0, 1, 2, 3), x = __builtin_shufflevector(u, v, 0, 2, 4, 6), y = __builtin_shufflevector(u, v, 1, 3, 5, 7); return x + (y - x) * r; }
IN u32 osc4(const Tb &t, u32 p, u32 in, int m, float *__restrict L, float *__restrict R, float g, float h) {
  u4 P = {p, p + in, p + in * 2, p + in * 3}, I = {in * 4, in * 4, in * 4, in * 4}; bool two = t.fr > .001f; f4 F = {t.fr, t.fr, t.fr, t.fr}, G = {g, g, g, g}, H = {h, h, h, h};
  for (int j = 0; j < m; j += 4) { u4 q = P >> t.sh; f4 r = __builtin_convertvector((P << t.bt) >> 1, f4) * 4.6566129e-10f, x = par4(t.a, q, r); if (two) x += (par4(t.b, q, r) - x) * F;
    f4 l; __builtin_memcpy(&l, L + j, 16); l += x * G; __builtin_memcpy(L + j, &l, 16); if (R) { __builtin_memcpy(&l, R + j, 16); l += x * H; __builtin_memcpy(R + j, &l, 16); } P += I; }
  return p + in * m;
}
IN float tl(const Tb &t, u32 p) { u32 q = p >> t.sh, n = (q + 1) & t.mk; float r = (float)(p << t.bt) * 2.3283064e-10f, x = t.a[q] + (t.a[n] - t.a[q]) * r, y = t.b[q] + (t.b[n] - t.b[q]) * r; return x + (y - x) * t.fr; }
static void marStart(V &v, Ch &c, float n) {
  W &w = ws[&v - vs]; for (u32 i = 0; i < sizeof(W) / 4; i++) ((int *)&w)[i] = 0; float *Q = c.Q;
  for (int i = 0; i < 18; i++) w.ph[i] = Q[(i / 9) * 10 + 5] > 1 ? U32((i + 1) * 1640531527u) : 0; w.rn = rnd(); if ((int)Q[MFT] == 5 || (int)Q[MFT] == 16) for (float &x : comb_[&v - vs][0]) x = 0;
  v.gl = c.last >= 0 && Q[MGL] > 0 ? c.last - n : 0; c.last = n; if (Q[MMO] > 0) for (V &o : vs) if (&o != &v && o.k == MAR && o.ch == v.ch) { o.bye = 1; o.tv = .01f; }
}
IN float lfo(const float *t, float p) { p = cl(p, 0, 1) * 63; int i = (int)p; if (i > 62) i = 62; return t[i] + (t[i + 1] - t[i]) * (p - i); }
static void mar(V &v, int o) {
  Ch &c = C[v.ch]; float *Q = c.Q; int id = &v - vs; W &w = ws[id]; c.used = 1;
  float at = mx(.003f, Q[MA1]), pk = v.v * .55f, ra = pk / (at * SR), kd = 1 - ex(-ISR * 3 / Q[MD1]), kr = ex(-ISR / mx(.008f, Q[MR1] * .25f)), kb = v.bye ? ex(-ISR / v.tv) : 1;
  float X[7] = {0, 0, 0, 0, v.v, (v.n - 60) / 24, w.rn}; int ft = (int)Q[MFT]; bool st = false, m2 = Q[MEC] != 0, use[2] = {false, false};
  bool on[2]; for (int k = 0; k < 2; k++) { const float *q = Q + k * 10; on[k] = mt[(int)q[0]] != nullptr && q[7] > .003f; st |= on[k] && q[5] > 1 && q[8] > .01f; }
  for (int k = 0; k < 6; k++) { int s = (int)Q[MMX + k * 3]; m2 |= s == 1; if (s == 2 || s == 3) use[s - 2] = true; int d = (int)Q[MMX + k * 3 + 1]; if (s && (d == 10 || d == 11) && mt[(int)Q[(d - 10) * 10]]) on[d - 10] = true; }
  float n = 1 + 9 * Q[MDV], dg = (1 - .5f * Q[MDV]) / th(n); bool dr = Q[MDV] > .02f, see = v.ch == scopeCh && v.age == ages; Med md_; md_.ini(v.ch == scopeCh && visFx == -2);
  while (o < B) {
    int m = B - o < 16 ? B - o : 16; double T = now0 + o * (double)ISR; float tt = T - v.t, D[14] = {0};
    if (m2) { if (T >= v.tr) w.e2 *= ex(-m * ISR * 4 / Q[MR2]); else if (!w.st2) { w.e2 += m * ISR / mx(.002f, Q[MA2]); if (w.e2 >= 1) { w.e2 = 1; w.st2 = 1; } } else w.e2 += (Q[MS2] - w.e2) * (1 - ex(-m * ISR * 3 / Q[MD2])); X[1] = w.e2; }
    for (int k = 0; k < 2; k++) if (use[k] || see) { // 0 empieza con cada nota, 1 sigue a la canción, 2 una sola vuelta
      float &ph = k ? w.lf2 : v.lf; int md = (int)Q[MM1 + k * 2]; float len = Q[ML1 + k * 2]; if (md == 1 && btOn) { double q = ((T - bt.t) / bt.sp + bt.s) / len; ph = (float)(q - __builtin_floor(q)); } else { ph += m * ISR / (SPS * len); if (md == 2) ph = mn(ph, 1); else if (ph >= 1) ph -= (int)ph; } X[2 + k] = lfo(Q + LU + k * 64, ph); }
    for (int k = 0; k < 6; k++) { const float *q = Q + MMX + k * 3; int s = (int)q[0], d = (int)q[1]; if (!s || !d) continue; float a = q[2] * Q[MPM], x = X[s]; if (d == 1) D[1] += (s == 2 || s == 3 ? 2 * x - 1 : x) * a * ab(q[2]) * 24; else if (d == 7) D[7] += a > 0 ? (x - 1) * mn(a, 1) : x * mx(a, -1); else D[d] += x * a; }
    float base = 440 * ex2((v.n + v.nd * o - 69 + D[1] + (v.gl ? v.gl * mx(0, 1 - tt / mx(Q[MGL], .001f)) : 0)) / 12), L[16], R[16], y[16], z[16]; for (int i = 0; i < 16; i++) L[i] = R[i] = 0;
    float ps[2], wc[2], f0[2]; for (int k = 0; k < 2; k++) { const float *q = Q + k * 10; ps[k] = cl(q[1] + D[3 + k] + Q[MPW], 0, 1); wc[k] = cl(q[3] + D[5 + k] + Q[MPC], 0, 1); f0[k] = base * ex2(q[4] / 12); }
    if (see) { mv_[0] = ps[0]; mv_[1] = ps[1]; mv_[2] = wc[0]; mv_[3] = wc[1]; mv_[4] = v.lf; mv_[5] = w.lf2; }
    for (int k = 0; k < 2; k++) {
      const float *q = Q + k * 10; float lv0 = cl(q[7] + D[10 + k], 0, 1); if (!on[k] || lv0 < .003f) continue; md_.de(L, m); int U = (int)q[5], wm = (int)q[2]; float a = wc[k], lv = lv0 * .7f / __builtin_sqrtf(U), sl = 1, dd = .5f; if (a < .004f) wm = 0;
      if (wm == 1) sl = 1 + 7 * a; else if (wm == 2) { dd = .5f - .46f * a; sl = .5f / dd; } else if (wm == 3) { dd = 1 - .94f * a; sl = 1 / dd; } else if (wm == 4) sl = 1 + a; else if (wm == 5) sl = 1 + 7 * a * a;
      if (wm == 5) { int j2 = 1 - k; u32 p = w.ph[19 + k], in = U32(f0[j2] * ISR * 4294967296.f); if (mt[(int)Q[j2 * 10]]) { Tb t = tbl((int)Q[j2 * 10], ps[j2], f0[j2]); for (int j = 0; j < m; j++) { z[j] = tl(t, p); p += in; } } else for (int j = 0; j < m; j++) { z[j] = s01(p); p += in; } w.ph[19 + k] = p; float g = a * a * 1.6f; for (int j = 0; j < m; j++) { z[j] *= g; z[j] -= __builtin_floorf(z[j]); } }
      Tb t = tbl((int)q[0], ps[k], f0[k] * sl); if (D[3 + k] == 0 && Q[MPW] == 0) { if (t.fr < .06f) t.fr = 0; else if (t.fr > .94f) { t.a = t.b; t.fr = 0; } }
      for (int i = 0; i < U; i++) {
        float x = U > 1 ? 2.f * i / (U - 1) - 1 : 0, f = f0[k] * ex2(x * q[6] * .5f * mx(0, 1 + D[9] * 2) / 1200); u32 p = w.ph[k * 9 + i], in = U32(f * ISR * 4294967296.f); const float I32 = 2.3283064e-10f, F32 = 4294967040.f;
        if (!wm && !(m & 3)) { float pn = st ? x * q[8] * (k ? -1 : 1) : 0; w.ph[k * 9 + i] = osc4(t, p, in, m, L, st ? R : nullptr, st ? lv * __builtin_sqrtf(1 - pn) : lv, lv * __builtin_sqrtf(1 + pn)); continue; }
        switch (wm) {
          case 1: for (int j = 0; j < m; j++) { float h = p * I32, g = h * sl; y[j] = tl(t, U32((g - (int)g) * F32)) * mn(1, (1 - h) * 6); p += in; } break; // sync con cierre suave
          case 2: { float ia = .5f / dd, ib = .5f / (1 - dd); for (int j = 0; j < m; j++) { float h = p * I32; y[j] = tl(t, U32((h < dd ? h * ia : .5f + (h - dd) * ib) * F32)); p += in; } } break;
          case 3: for (int j = 0; j < m; j++) { float h = p * I32 * sl; y[j] = h < 1 ? tl(t, U32(h * F32)) : tl(t, 0); p += in; } break;
          case 4: for (int j = 0; j < m; j++) { u32 r = p < 2147483648u ? p * 2 : ~(p * 2); float u = tl(t, p); y[j] = u + (tl(t, r) - u) * a; p += in; } break;
          case 5: for (int j = 0; j < m; j++) { y[j] = tl(t, p + U32(z[j] * F32)); p += in; } break;
          case 6: { float N = 4 * ex2(6 * (1 - a)), iN = 1 / N; for (int j = 0; j < m; j++) { y[j] = tl(t, U32((int)(p * I32 * N) * iN * F32)); p += in; } } break;
          default: for (int j = 0; j < m; j++) { y[j] = tl(t, p); p += in; }
        }
        w.ph[k * 9 + i] = p;
        if (st) { float pn = x * q[8] * (k ? -1 : 1), g = lv * __builtin_sqrtf(1 - pn), h = lv * __builtin_sqrtf(1 + pn); for (int j = 0; j < m; j++) { L[j] += y[j] * g; R[j] += y[j] * h; } } else for (int j = 0; j < m; j++) L[j] += y[j] * lv;
      }
      md_.al(L, m, k, 1.43f);
    }
    if (Q[SBL] > .003f) { md_.de(L, m); u32 p = w.ph[18], in = U32(base * ex2(Q[SBO] / 12) * ISR * 4294967296.f); float g = Q[SBL] * .6f; for (int j = 0; j < m; j++) { float x = s01(p) * g; L[j] += x; R[j] += x; p += in; } w.ph[18] = p; md_.al(L, m, 2, 1.67f); }
    if (Q[NOL] > .003f) { md_.de(L, m); float a = Q[NOC] * Q[NOC], g = Q[NOL] * .6f; for (int j = 0; j < m; j++) { float x = rnd(); w.ns += (x - w.ns) * .12f; x = (w.ns * 2.2f * (1 - a) + x * a) * g; L[j] += x; R[j] += x; } md_.al(L, m, 3, 1.67f); }
    { const float a = 60 * ISR; for (int i = 0; i < m; i++) { w.dl += (L[i] - w.dl) * a; L[i] -= w.dl; } if (st) for (int i = 0; i < m; i++) { w.dr += (R[i] - w.dr) * a; R[i] -= w.dr; } }
    if (ft) pf(ft, cl(Q[MCU] * ex2(Q[MEC] * w.e2 + D[2] * 5 + Q[MKT] * (v.n - 60) / 12), 30, 18000), cl(Q[MRE] + D[12], 0, 1), L, R, m, st, w.f1, comb_[id][0], w.cw, cl(Q[MFV] + D[13], 0, 1));
    w.cw += m; if (dr) { for (int i = 0; i < m; i++) L[i] = th(L[i] * .8f * n) * dg; if (st) for (int i = 0; i < m; i++) R[i] = th(R[i] * .8f * n) * dg; }
    float vo = mx(0, 1 + D[7]) * Q[MPV], pn = cl(D[8], -1, 1), a = vo * mn(1, 1 - pn) * (st ? 1 : .7071f), b = vo * mn(1, 1 + pn) * (st ? 1 : .7071f); if (!w.on) { w.on = 1; w.gl = a; w.gr = b; } float da = (a - w.gl) / m, db_ = (b - w.gr) / m; const float *rr = st ? R : L;
    float E[16]; double left = (v.tr - T) * SR; int jr = v.rel || left <= 0 ? 0 : left >= m ? m : (int)__builtin_ceil(left);
    for (int j = 0; j < jr; j++) { if (!v.st) { v.e += ra; if (v.e >= pk) { v.e = pk; v.st = 1; } } else v.e += (pk * Q[MS1] - v.e) * kd; v.kg *= kb; E[j] = v.e * v.kg; }
    if (jr < m) { v.rel = 1; for (int j = jr; j < m; j++) { v.e *= kr; v.kg *= kb; E[j] = v.e * v.kg; } }
    { float *__restrict l = c.L + o, *__restrict r = c.R + o; float ga = w.gl, gb = w.gr; for (int j = 0; j < m; j++) { float t = j + 1; l[j] += L[j] * E[j] * (ga + da * t); r[j] += rr[j] * E[j] * (gb + db_ * t); } w.gl = ga + da * m; w.gr = gb + db_ * m; }
    o += m;
  }
  md_.fin(v.e * v.kg); if ((v.rel && v.e < 6e-5f) || v.kg < 1e-4f || (v.st && Q[MS1] < .002f && v.e < 6e-5f)) v.k = 0;
}
static void start(const Ev &e) {
#ifdef PULSO_VST
  if (e.k == 10) { int o = e.t > now0 ? (int)((e.t - now0) * SR) : 0; if (vst_.evento) vst_.evento(e.sl, 3, o < B ? o : B - 1, e.id, 0, e.n); return; }
#endif
  if (e.k == 9) { for (V &v : vs) if (v.k == CLP && v.u[1] < 16 && v.t < e.t - .05) { v.bye = 1; v.tv = .012f; } return; }
  if (e.fl == 1 || e.fl == 2) for (V &v : vs) if (v.k == SMP && v.hat) { v.bye = 1; v.tv = .008f; }
  if (e.k != CLP && e.k != CLK && e.t > C[e.ch].trg + 1e-3) { C[e.ch].trg0 = C[e.ch].trg; C[e.ch].trg = e.t; }
  if (e.k == CLP && e.fl == 16) for (V &v : vs) if (v.k == CLP && v.ch == e.ch && v.u[1] >= 16) { v.bye = 1; v.tv = .004f; } // slicer: un corte apaga al anterior
  V &v = *take(); Ch *c = &C[e.ch]; for (u32 i = 0; i < sizeof(V) / 4; i++) ((int *)&v)[i] = 0;
  v.k = e.k; v.ch = e.ch; v.id = e.id; v.t = e.t < now0 ? now0 : e.t; v.n = e.n; v.v = e.v; v.kg = 1; v.age = ++ages; v.sl = e.sl; v.tr = e.d < 0 ? 1e18 : v.t + e.d; v.pn = e.pn;
#ifdef PULSO_VST
  if (v.k == VSN) { v.e = (float)(int)(e.n + .5f); int o = (int)((v.t - now0) * SR); if (vst_.evento) vst_.evento(v.sl, 1, o < 0 ? 0 : o < B ? o : B - 1, v.id, (int)v.e, v.v); return; }
#endif
  if (v.k == PRI) { priStart(v, *c, e.n); return; } if (v.k == MAR) { marStart(v, *c, e.n); return; }
  if (v.k == SYN) {
    float *P = c->P; v.u[0] = P[MIX] < .99f ? (int)P[U1] : 0; v.u[1] = P[MIX] > .01f ? (int)P[U2] : 0;
    bool uni = P[U1] > 1 || P[U2] > 1; for (int i = 0; i < 14; i++) v.ph[i] = uni ? U32((i + 1) * 1640531527u) : 0;
    v.amp = uni ? 1 : .7071f; v.fe = 1; v.gl = c->last >= 0 && P[GL] > 0 ? c->last - e.n : 0; c->last = e.n;
    if (P[MONO] > 0) for (V &o : vs) if (&o != &v && o.k == SYN && o.ch == e.ch) { o.bye = 1; o.tv = .01f; }
  } else if (v.k != CLK) {
    Slot &s = SL[e.sl]; if (!s.d) { v.k = 0; return; }
    v.inc = s.sr * ISR * ex2(e.n / 12); v.pos = e.o * s.sr; v.end = e.k == CLP && e.d > 0 ? mn(s.n, (float)(v.pos + e.d * s.sr)) : s.n; v.hat = e.fl == 2; v.amp = s.ch > 1 ? 1 : .7071f; bool h = e.k == SMP && e.fl < 4;
    v.fi = e.k == CLP ? e.fl == 8 && e.o == 0 ? .0003f : .004f : h ? .0002f : .0015f; v.fo = h ? 0 : .004f;
    v.fa = v.fb = 0; if (e.k == CLP) { v.u[1] = e.fl; if (e.fa > 0) v.fa = 1 / (e.fa * s.sr); if (e.fb > 0) v.fb = 1 / (e.fb * s.sr); v.p0 = v.pos - e.fp * s.sr; }
    if (v.pos >= v.end) v.k = 0;
    if (e.k == PNO) { v.fi = mx(.0008f, c->Q[3]); v.fo = .01f; v.u[0] = e.fl; for (V &o : vs) if (&o != &v && o.k == PNO && o.ch == v.ch && o.u[0] == e.fl && !o.bye) { o.bye = 1; o.tv = .06f; } } // repetir una tecla apaga la anterior
  }
}
static void syn(V &v, int o) {
  Ch &c = C[v.ch]; float *P = c.P; c.used = 1; float at = mx(.003f, P[A_]), ra = v.v * .55f / (at * SR), pk = v.v * .55f, kd = 1 - ex(-ISR * 3 / P[D_]), kr = ex(-ISR / mx(.008f, P[R_] * .25f)), kb = v.bye ? ex(-ISR / v.tv) : 1;
  float oL[16], oR[16], hi = cl(P[CUT] + P[ENV] * (.4f + .6f * v.v), 40, 18000), lo = cl(P[CUT], 40, 18000); int ft = (int)P[FT];
  float Q = ft == 1 ? mx(.1f, P[RES]) : db(P[RES]), lr = 1 / (SPS * P[LR]), n = 1 + .45f * 20 * P[DRV], dg = (1 - .025f * 20 * P[DRV]) / th(n); Med md_; md_.ini(v.ch == scopeCh && visFx == -2);
  while (o < B) {
    int m = B - o < 16 ? B - o : 16; double T = now0 + o * (double)ISR; float tt = T - v.t, lf = sn(v.lf); v.lf += lr * m * ISR; if (v.lf > 1) v.lf -= 1;
    float la = P[LA], pit = P[LT] == 1 ? 2.f * la * lf : 0, cm = P[LT] == 0 ? ex2(la * lf * 2.1666667f) : 1, tr1 = P[LT] == 2 ? 1 - .5f * la + .5f * la * lf : 1, tr0 = v.tv && !v.bye ? v.tv : tr1; if (!v.bye) v.tv = mx(tr1, 1e-6f); else tr0 = tr1;
    if (tt > P[A_]) v.fe *= ex(-m * ISR * 2.5f / P[D_]);
    float g = v.gl ? v.gl * mx(0, 1 - tt / mx(P[GL], .001f)) : 0, base = 440 * ex2((v.n + v.nd * o - 69 + g + pit) / 12);
    for (int i = 0; i < m; i++) oL[i] = oR[i] = 0;
    for (int k = 0; k < 2; k++) {
      int u = v.u[k]; if (!u) continue; md_.de(oL, m); float mixg = (k ? P[MIX] : 1 - P[MIX]) / __builtin_sqrtf(u), f0 = base * ex2(P[O1 + k]); int w = (int)P[W1 + k];
      for (int i = 0; i < u; i++) {
        float x = u > 1 ? 2.f * i / (u - 1) - 1 : 0, ct = u > 1 ? x * P[DET] * .5f + (k ? 1.5f : -1.5f) : (k ? .5f : -.5f) * P[DET], f = f0 * ex2(ct / 1200), pn = u > 1 ? x * P[WID] * (k ? -1 : 1) : 0;
        float gl = mixg * __builtin_sqrtf(1 - pn), gr = mixg * __builtin_sqrtf(1 + pn); u32 ph = v.ph[k * 7 + i], in = U32(f * ISR * 4294967296.f); const float *t = sinT;
        if (w) { int mp = (int)__builtin_ceilf(lg2(2050 * f * ISR)); t = wt[w - 1][mp < 0 ? 0 : mp > 10 ? 10 : mp]; }
        for (int j = 0; j < m; j++) { u32 q = ph >> 21; float r = (ph & 0x1fffff) * 4.76837e-7f, y = t[q] + (t[q + 1] - t[q]) * r; oL[j] += y * gl; oR[j] += y * gr; ph += in; }
        v.ph[k * 7 + i] = ph;
      }
      md_.al(oL, m, k, 1);
    }
    if (P[NOI] > 0) { md_.de(oL, m); for (int j = 0; j < m; j++) { float y = rnd() * P[NOI] * .5f; oL[j] += y; oR[j] += y; } md_.al(oL, m, 2, 2); }
    Svf q = svf((lo + (hi - lo) * v.fe) * cm, Q); float dt = (tr1 - tr0) / m; bool dr = P[DRV] > .02f;
    for (int j = 0; j < m; j++) {
      float a = sv(q, oL[j], v.l1, v.l2, ft), b = sv(q, oR[j], v.r1, v.r2, ft);
      if (dr) { a = th(a * .7f * n) * dg; b = th(b * .7f * n) * dg; }
      if (T + j * (double)ISR >= v.tr) v.rel = 1;
      if (v.rel) v.e *= kr; else if (!v.st) { v.e += ra; if (v.e >= pk) { v.e = pk; v.st = 1; } } else v.e += (pk * P[S_] - v.e) * kd;
      v.kg *= kb; float e = v.e * v.kg * v.amp * (tr0 + dt * j); c.L[o + j] += a * e; c.R[o + j] += b * e;
    }
    o += m;
  }
  md_.fin(v.e * v.kg); if ((v.rel && v.e < 2e-5f) || v.kg < 1e-4f || (v.st && P[S_] < .002f && v.e < 2e-5f)) v.k = 0;
}
static void smp(V &v, int o) {
  Slot &s = SL[v.sl]; Ch &c = C[v.ch]; if (!s.d) { v.k = 0; return; } c.used = 1; float kb = v.bye ? ex(-ISR / v.tv) : 1, a = v.v * v.amp / 32768, fi = 1 / (v.fi * SR), fo = v.fo ? v.inc > 0 ? 1 / (v.fo * SR * (float)v.inc) : 0 : 0;
  const short *d = s.d; int C2 = s.ch > 1, N = mn(s.n, (float)v.end);
  for (; o < B; o++) {
    int i = (int)v.pos; if (i >= N) { v.k = 0; return; } float r = v.pos - i, y[2];
    for (int h = 0; h <= C2; h++) { const short *q = d + h; int S = s.ch; float m1 = q[(i ? i - 1 : 0) * S], p0 = q[i * S], p1 = i + 1 < N ? q[(i + 1) * S] : 0, p2 = i + 2 < N ? q[(i + 2) * S] : 0, k1 = (p1 - m1) * .5f, k2 = m1 - 2.5f * p0 + 2 * p1 - .5f * p2, k3 = (p2 - m1) * .5f + 1.5f * (p0 - p1); y[h] = ((k3 * r + k2) * r + k1) * r + p0; }
    v.e = mn(1, v.e + fi); v.kg *= kb; float g = a * v.e * v.kg; if (fo) g *= mn(1, (N - (float)v.pos) * fo); if (v.fa > 0) g *= mn(1, mx(0, (float)(v.pos - v.p0) * v.fa)); if (v.fb > 0) g *= mn(1, (float)(v.end - v.pos) * v.fb);
    c.L[o] += y[0] * g; c.R[o] += y[C2] * g; v.pos += v.inc; v.inc += v.inc * v.ki;
  }
  if (v.kg < 1e-4f) v.k = 0;
}
// Piano de samples. Q: 0 tono, 1 cola, 2 ancho, 3 ataque, 4 nivel
static void pno(V &v, int o) {
  Slot &s = SL[v.sl]; Ch &c = C[v.ch]; if (!s.d || s.ch != 2) { v.k = 0; return; } c.used = 1; float *Q = c.Q, kb = v.bye ? ex(-ISR / v.tv) : 1, kr = ex(-ISR / mx(.02f, Q[1] * (v.u[0] > 89 ? 1.6f : v.u[0] < 45 ? .42f : .3f))), a = v.v * Q[4] / 32768, fi = 1 / (v.fi * SR), fo = 1 / (v.fo * SR * (float)v.inc);
  float hi = Q[0] < 0 ? 1 + Q[0] : 1 + 1.4f * Q[0], lo = 1 - .25f * mx(0, Q[0]), k = 1 - ex(-2 * PI * 1100 * ISR), wd = Q[2]; const short *d = s.d; int N = s.n; double T = now0 + o * (double)ISR;
  for (; o < B; o++, T += ISR) {
    int i = (int)v.pos; if (i >= N - 3) { v.k = 0; return; } float r = v.pos - i, y[2]; const short *q = d + i * 2; int p = i ? -2 : 0;
    for (int h = 0; h < 2; h++, q++) { float m1 = q[p], p0 = q[0], p1 = q[2], p2 = q[4], k1 = (p1 - m1) * .5f, k2 = m1 - 2.5f * p0 + 2 * p1 - .5f * p2, k3 = (p2 - m1) * .5f + 1.5f * (p0 - p1); y[h] = ((k3 * r + k2) * r + k1) * r + p0; }
    v.l1 += (y[0] - v.l1) * k; v.r1 += (y[1] - v.r1) * k; float l = v.l1 * lo + (y[0] - v.l1) * hi, z = v.r1 * lo + (y[1] - v.r1) * hi, mi = (l + z) * .5f, sd = (l - z) * .5f * wd;
    v.e = mn(1, v.e + fi); if (T >= v.tr) v.kg *= kr; v.kg *= kb; float g = a * v.e * v.kg * mn(1, (N - 3 - (float)v.pos) * fo); c.L[o] += (mi + sd) * g; c.R[o] += (mi - sd) * g; v.pos += v.inc; v.inc += v.inc * v.ki;
  }
  if (v.kg < 1e-4f) v.k = 0;
}
// ---------- Golpe: batería sintetizada ----------
// Calcula un golpe completo a 44.1 kHz y devuelve su largo. Las envolventes se multiplican paso a paso, sin exponenciales por muestra.
const int GN = 132300; static float gA[GN], gB[GN], gP[24];
EX float *golP() { return gP; }
EX float *golL() { return gA; }
EX float *golR() { return gB; }
struct Ex { float v, k; Ex(float a, float t) : v(a), k(ex(-1 / (44100 * t))) {} float n() { float r = v; v *= k; if (v < 1e-12f) v = 0; return r; } };
struct Fl { float a, b, c, k, x = 0, y = 0; int t; Fl(int t_, float f, float q) : t(t_) { f = mn(f, 20000) / 88200; float g = sn(f) / sn(f + .25f); k = 1 / q; a = 1 / (1 + g * (g + k)); b = g * a; c = g * b; } float n(float v) { float w = v - y, u = a * x + b * w, z = y + b * x + c * w; x = 2 * u - x + 1e-20f; y = 2 * z - y; return t == 0 ? z : t == 1 ? u * k : v - k * u - z; } };
// Percusión: 8 resonancias (piel, madera o metal) + ruido en 8 bandas con caída propia, granos y sala corta. Llena gA y gB, devuelve muestras
static int percu(float *p, float D, float dn) {
  const float T = 1 / 44100.f; static float rv[2][8192];
  static const float RT[3][8] = {{1, 1.594f, 2.136f, 2.296f, 2.653f, 2.918f, 3.156f, 3.5f}, {1, 1.87f, 2.757f, 3.62f, 5.404f, 6.71f, 8.933f, 11.2f}, {1, 1.483f, 1.932f, 2.546f, 2.63f, 3.897f, 5.14f, 6.72f}};
  static const float DR[8] = {-.35f, .4f, -.7f, .8f, -.55f, .62f, .9f, -.85f}; // lado de cada resonancia
  float f = p[0], mt = p[1] * 2, d = p[2], bd = p[3], br = p[4], bl = p[5], nl = p[6], nt = p[7], nw = p[8], nd = p[9], nc = p[10], na = p[11], gs = p[13], rm = p[14], ck = p[16], w = p[17], nh = p[18]; int gr = (int)(p[12] + .5f), m0 = mt < 1 ? 0 : 1; float mx_ = mt - m0;
  int n = (int)mn(GN, 44100 * (mx(d, nd * (1 + .8f * ab(nc))) * 4.2f + na + nh + gr * gs + .03f + rm * .35f)); for (int i = 0; i < n; i++) gA[i] = gB[i] = 0;
  // cuerpo: osciladores que giran, con el tono cayendo al inicio
  for (int k = 0; k < 8; k++) {
    float q = RT[m0][k] + (RT[m0 + 1][k] - RT[m0][k]) * mx_, g = bl * ex2(-k * (2.4f - 2.2f * br)) * (k ? 1 : .9f), dk = d * .3f / (1 + k * (1.35f - 1.1f * br)), ph = 0, e = g, ke = ex(-T / mx(dk, .0008f)), b = bd, kb = ex(-T / .014f), fk = f * q; if (g < .002f || fk > 17000) continue;
    float gl = 1 - w * .5f * mx(0, DR[k]) * (k > 0), gg = 1 - w * .5f * mx(0, -DR[k]) * (k > 0);
    for (int i = 0; i < n && e > 2e-5f; i++) { ph += mn(fk * (b > .001f ? ex2(b) : 1), 19000) * T; if (ph > 1) ph -= 1; float y = sn(ph) * e; gA[i] += y * gl; gB[i] += y * gg; e *= ke; b *= kb; }
  }
  // ruido: cada banda con su nivel (campana alrededor de su tono) y su propia caída
  for (int c = 0; c < 2 && nl > 0; c++) {
    if (c && w < .01f) break;
    for (int k = 0; k < 8; k++) {
      float fc = 260 * ex2(k * .82f), o = lg2(fc / nt) / nw, g = nl * ex2(-o * o * 2.2f) * .9f, dk = nd * .3f * ex2(-nc * (k - 3.5f) * .55f), ke = ex(-T / mx(dk, .0006f)), kf = ex(-T / mx(dk * .16f, .0004f)); if (g < .003f) continue;
      int hl = 0, nhi = (int)(nh * 44100); Fl b1(1, fc, 1.5f), b2(1, fc * 1.18f, 1.5f); float e = 0, ef = 0, at = 0, ka = 1 - ex(-T / mx(na * .4f, .00008f)); int j = 0;
      u32 sv = rs; rs = sv + (c ? 7919 * (k + 1) : 0) + k * 104729;
      for (int i = 0; i < n; i++) {
        if (j < gr && i >= (int)(j * gs * 44100)) { float a = j == gr - 1 ? 1 : .62f + .12f * j; e = mx(e, a * .55f); ef = a * .75f; at = j ? at * .4f : 0; j++; hl = i + nhi; }
        float v = rnd(), y = b2.n(b1.n(v)) * (e + ef) * at * g * 1.6f; at += (1 - at) * ka; if (j < gr) e *= mn(ke, ex(-T / mx(gs * .5f, .001f))); else if (i >= hl) e *= ke; ef *= kf; (c ? gB : gA)[i] += y;
      if (j == gr && e + ef < 2e-5f) break;
      } rs = sv;
    }
  }
  if (w < .01f) for (int i = 0; i < n; i++) if (nl > 0) gB[i] = gA[i];
  if (ck > 0) { float e = ck * 1.4f, l = 0; for (int i = 0; i < 300; i++) { float v = rnd(), h = v - l; l = v; e *= .972f; gA[i] += h * e; gB[i] += h * e; } }
  for (int i = 0; i < n; i++) { gA[i] = th(gA[i] * D) * dn; gB[i] = th(gB[i] * D) * dn; }
  // sala: reflejos cortos y cola breve
  if (rm > 0) {
    static const int TP[6] = {367, 593, 911, 1289, 1723, 2111}; __builtin_memset(rv, 0, sizeof rv); float lp0 = 0, lp1 = 0, fb = .42f + .3f * rm;
    for (int i = 0; i < n; i++) { float a = 0, b = 0; for (int k = 0; k < 6; k++) { float x = rv[k & 1][(i - TP[k]) & 8191], z = rv[(k + 1) & 1][(i - TP[k] - 97) & 8191]; a += k & 2 ? -x : x; b += k & 1 ? -z : z; } a *= .41f; b *= .41f; lp0 += (a - lp0) * .55f; lp1 += (b - lp1) * .55f; rv[0][i & 8191] = gA[i] + lp1 * fb; rv[1][i & 8191] = gB[i] + lp0 * fb; gA[i] += lp0 * rm * .8f; gB[i] += lp1 * rm * .8f; }
  }
  return n;
}
EX int golpe(int kind, int seed) { // 0 kick, 1 snare, 2 clap, 3 hat, 4 percusión
  float *p = gP; u32 old = rs; rs = seed * 2654435761u + 99; const float T = 1 / 44100.f; float dr = p[7], D = 1 + dr * dr * 14, dn = 1 / th(D); int n; bool st = false;
  auto sat = [&](float x) { return th(x * D) * dn; };
  if (kind == 0) { // tono, golpe, caída, largo, click, brillo, cuerpo, saturación, sostén, largo del click
    float ho = p[8], ck = p[9]; n = (int)mn(GN, 44100 * (p[3] * 3.2f + .12f + ho)); int cn = ck > 0 ? (int)mn(n, 44100 * mx(.03f, ck * 5)) : 1323; Ex c3(ck > 0 ? .3f : 0, mx(ck, .001f)); Fl e1(1, p[5], .9f), e2(2, p[5] * .6f, .7f); Ex pa(p[1] * .72f, p[2]), pb(p[1] * .28f, p[2] * .16f), am(1, p[3] * .5f), c1(2.2f, .0028f), c2(.8f, .0009f); float ph = 0, hm = p[6], g = 1 + hm * 5; int h = (int)((ho > 0 ? ho : mn(.03f, p[3] * .12f)) * 44100);
    for (int i = 0; i < n; i++) {
      ph += mn(p[0] * ex2(pa.n() + pb.n()), 9000) * T; if (ph > 1) ph -= 1; float a = i < h ? 1 : am.n(), y = sn(ph); if (hm > 0) y = y * (1 - hm * .4f) + th(y * g + hm * .25f) * hm * .55f; y = sat(y * a * mn(1, i * T / .0006f + .15f));
      if (i < cn) { float c = rnd(), z = c3.n(); y += (e1.n(c) * (c1.n() + z) + e2.n(c) * (c2.n() + z)) * p[4]; } gA[i] = y;
    }
  } else if (kind == 1) { // tono, cuerpo, largo, bordona, cola, brillo, chasquido
    n = (int)mn(GN, 44100 * (mx(p[2], p[4]) * 3.2f + .05f)); Fl h(2, mx(300, p[5] * .28f), .7f), b(1, p[5], .75f), c1(2, p[5] * .7f, .8f); float a = 0, c = 0, tb = p[2] * .45f, tn = p[4] * .42f; Ex v(.55f, .012f), ea(1, tb), eb(.55f, tb * .62f), n1(.8f, tn), n2(.35f, tn * .22f), sp(p[6] * 1.3f, .0022f);
    for (int i = 0; i < n; i++) { float k = 1 + v.n(); a += p[0] * k * T; c += p[0] * 1.79f * k * T; a -= (int)a; c -= (int)c; float w = rnd(), y = (sn(a) * ea.n() + sn(c) * eb.n()) * p[1] * .9f + (h.n(w) * .55f + b.n(w) * 1.2f) * (n1.n() + n2.n()) * p[3] * mn(1, i * T / .0012f); gA[i] = sat(y) + c1.n(w) * sp.n(); }
  } else if (kind == 2) { // manos, separación, soltura, tono, filo, cola, ancho
    int N = (int)(p[0] + .5f); st = p[6] > .01f; n = (int)mn(GN, 44100 * (p[5] * 3.2f + p[1] * N * 1.4f + .03f)); float at[8], lv[8]; for (int i = 0; i < N; i++) { at[i] = i ? mx(at[i - 1] + .002f, i * p[1] * (1 + rnd() * p[2] * .6f)) : 0; lv[i] = i == N - 1 ? 1 : .75f + rnd() * .25f * p[2]; }
    for (int ch = 0; ch <= st; ch++) {
      Fl a(1, p[3], .7f + p[4] * 3.2f), b(1, p[3] * 2.1f, 1), c(2, p[3] * .55f, .7f); float *o = ch ? gB : gA, e = 0; int k = -1, off = ch ? (int)(p[6] * p[2] * 132) : 0; Ex z(0, .0042f), t1(0, p[5] * .4f), t2(0, .002f);
      for (int i = 0; i < n; i++) { while (k + 1 < N && i - off >= (int)(at[k + 1] * 44100)) { k++; z = Ex(lv[k], k == N - 1 ? .009f : .0042f); if (k == N - 1) { t1.v = .55f; t2.v = 1; } } e = z.n(); if (k == N - 1) e += t1.n() * (1 - t2.n()); float w = rnd(); o[i] = sat(c.n(a.n(w) * 1.5f + b.n(w) * .35f + w * .1f) * e * 1.6f); }
    }
    if (st) for (int i = 0; i < n; i++) gB[i] = gA[i] * (1 - p[6]) + gB[i] * p[6];
  } else if (kind == 4) { D = 1 + p[15] * p[15] * 14; dn = 1 / th(D); n = percu(p, D, dn); st = true;
  } else { // tono, metal, largo, filtro, brillo, ataque, ancho
    st = p[6] > .01f; n = (int)mn(GN, 44100 * (p[2] * 3.4f + .02f)); static const float F[6] = {205.3f, 304.4f, 369.6f, 522.7f, 540, 800}; float ph[6], d[6]; for (int j = 0; j < 6; j++) { ph[j] = j * .137f; d[j] = F[j] * p[0] * 1.35f * T; }
    Fl a0(2, p[3], .8f), b0(2, p[3] * .9f, .7f), c0(1, mn(15000, p[3] * 1.45f), 1.6f), a1 = a0, b1 = b0, c1 = c0; float td = p[2] * .42f; Ex e1(.85f, td), e2(.15f, td * .2f), e3(p[5] * 1.2f, .0018f);
    for (int i = 0; i < n; i++) {
      float s = 0; for (int j = 0; j < 6; j++) { float q = d[j], x = ph[j] += q; if (x >= 1) x = ph[j] -= 1; float y = x < .5f ? 1 : -1; for (int k = 0; k < 2; k++) { float z = k ? (x < .5f ? x + .5f : x - .5f) : x, bl = 0; if (z < q) { z /= q; bl = z + z - z * z - 1; } else if (z > 1 - q) { z = (z - 1) / q; bl = z * z + z + z + 1; } y += k ? -bl : bl; } s += y; }
      float e = ((e1.n() + e2.n()) * mn(1, i * T / .0004f + .2f) + e3.n()) * 1.5f, m = s * .23f * p[1] + rnd() * (1 - p[1]) * .9f, y; if (st) { float w = rnd() * .3f * p[6]; y = b1.n(a1.n(m - w)); gB[i] = sat((y + c1.n(y) * p[4] * 1.8f) * e); m += w; } y = b0.n(a0.n(m)); gA[i] = sat((y + c0.n(y) * p[4] * 1.8f) * e);
    }
  }
  float m = 1e-9f; for (int c = 0; c <= st; c++) { float *o = c ? gB : gA; for (int i = 0; i < n; i++) { if (n - i < 900) o[i] *= (n - i) / 900.f; m = mx(m, ab(o[i])); } } m = .95f / m; for (int i = 0; i < n; i++) gA[i] *= m; if (st) for (int i = 0; i < n; i++) gB[i] *= m;
  rs = old; return st ? -n : n;
}
// al cambiar el orden de los efectos la onda salta: la diferencia se apaga en unos 6 ms
static void smooth(Ch &c) {
  if (c.mvd) { c.jL = c.oL - c.L[0]; c.jR = c.oR - c.R[0]; c.mvd = 0; } c.oL = c.L[B - 1]; c.oR = c.R[B - 1];
  if (c.jL == 0 && c.jR == 0) return; float k = ex(-ISR / .002f); for (int j = 0; j < B; j++) { c.L[j] += c.jL; c.R[j] += c.jR; c.jL *= k; c.jR *= k; } if (ab(c.jL) + ab(c.jR) < 1e-5f) c.jL = c.jR = 0;
}
static float oL[B], oR[B], kl[B], cs[16], cm[1024]; static u32 cw = 0;
EX float *outL() { return oL; }
EX float *outR() { return oR; }
EX void quita(int id) { for (int i = 0; i < evn; i++) if (ev[i].id == id) ev[i].on = 0; } // una nota que ya no va: se cancela antes de empezar
static float npan = 0; EX void nextPan(float p) { npan = p; } // paneo propio de la nota que sigue
EX int post(int k, int ch, int sl, int id, int fl, double t, float n, float v, float d, float o) { if (evn >= EN) return 0; ev[evn++] = {t, k, ch, sl, id, fl, n, v, d, o, 1, 0, 0, 0, npan}; return 1; }
// va justo después del bloque al que pertenece; p: cuánto del bloque ya pasó al empezar
EX void fade(float a, float b, float p) { if (evn && ev[evn - 1].k == CLP) { Ev &e = ev[evn - 1]; e.fa = a; e.fb = b; e.fp = p; } }
EX void noteOff(int id, double t) { for (V &v : vs) if ((v.k == SYN || v.k == PRI || v.k == PNO || v.k == MAR || v.k == 8) && v.id == id) v.tr = t < v.t + .01 ? v.t + .01 : t; for (int i = 0; i < evn; i++) if (ev[i].id == id) ev[i].d = mx(.01f, t - ev[i].t); }
// canales convertidos en audio: leer el sonido de un canal y cortar su audio cuando vuelve en vivo
EX float *chL(int c) { return C[c].L; }
EX float *chR(int c) { return C[c].R; }
EX int chU(int c) { return C[c].used; }
EX void cut(int c) { for (V &v : vs) if (v.k == CLP && v.ch == c) { v.bye = 1; v.tv = .012f; } for (int i = 0; i < evn; i++) if (ev[i].k == CLP && ev[i].ch == c) ev[i].on = 0; }
static int raw_ = 0; EX void raw(int v) { raw_ = v; }
EX void hush() { evn = rn = btOn = btW = sdn = 0; for (V &v : vs) if (v.k) { v.bye = 1; v.tv = .012f; } }
// ---------- espectro ----------
// Mide hasta dos canales a la vez con un banco de filtros por octava. Solo trabaja con la pantalla abierta.
// Las dos octavas altas van a frecuencia completa; cada octava siguiente, a la mitad: así todo el banco cuesta casi lo mismo que ellas.
struct SpS { float z[12][6][4], d[11][6], ms[66], pk[66]; int ph[11]; };
static SpS spS[4]; static int spCh[2] = {-1, -1}, spAt = -1, spDet = 0, spB = 3, spN = 31; static unsigned char spSeen[2]; static unsigned spW = 0;
static float spR[4][8192], spK[135], spA[12];
EX float *spC() { return spK; } EX float *spRing(int i) { return spR[i]; } EX float *spMs(int i) { return spS[i].ms; } EX float *spPk(int i) { return spS[i].pk; } EX unsigned spPos() { return spW; }
EX void spPosFx(int i) { spAt = i; } // en qué lugar de la cadena mira el efecto Espectro (-1: la salida del canal)
EX void spSet(int a, int b, int det, int bpo, int n, float tau) {
  spCh[0] = a; spCh[1] = b; spDet = det; spB = bpo; spN = n; for (int g = 0; g < 12; g++) spA[g] = 1 - ex(-ISR * (g < 2 ? 1 : 1 << (g - 1)) / tau);
  __builtin_memset(spS, 0, sizeof spS); __builtin_memset(spR, 0, sizeof spR);
}
static void spRun(SpS &s, const float *x) {
  float b[B]; for (int j = 0; j < B; j++) b[j] = x[j]; int n = B, k = spN - 1;
  for (int g = 0; k >= 0; g++) {
    if (g > 1) { // paso bajo y quedarse con una de cada dos
      float *d = s.d[g - 2]; int m = 0, &h = s.ph[g - 2]; const float *c = spK + 120;
      for (int j = 0; j < n; j++) { float v = b[j]; for (int q = 0; q < 3; q++) { const float *e = c + q * 5; float *z = d + q * 2, y = e[0] * v + z[0]; z[0] = e[1] * v - e[3] * y + z[1]; z[1] = e[2] * v - e[4] * y + 1e-18f; v = y; } if (h ^= 1) b[m++] = v; }
      n = m;
    }
    for (int i = spB - 1; i >= 0 && k >= 0; i--, k--) {
      const float *c = spK + (g ? 60 : 0) + i * 10; float *z = s.z[g][i], e = s.ms[k], p = s.pk[k], a = spA[g];
      for (int j = 0; j < n; j++) { float y = c[0] * b[j] + z[0]; z[0] = z[1] - c[3] * y; z[1] = -c[0] * b[j] - c[4] * y + 1e-18f; float w = c[5] * y + z[2]; z[2] = z[3] - c[8] * w; z[3] = -c[5] * y - c[9] * w + 1e-18f; e += (w * w - e) * a; p = mx(p, ab(w)); }
      s.ms[k] = e + 1e-20f; s.pk[k] = p;
    }
  }
}
// ---------- medidores de sonoridad (ITU-R BS.1770 / EBU R 128) ----------
// Bloques de 100 ms: momentáneo = 4, RMS y fase = 3, corto = 30. El integrado y el rango salen de histogramas de 0,1 LU,
// así la memoria no crece aunque se mida una hora. Solo corre con la pantalla del Espectro abierta.
enum { LH = 900 };
struct LmB { double k, l, r, x; float tp; };
struct Lm { double z[2][4], ce[2][LH], th[LH + 1]; unsigned cn[2][LH]; LmB b[30], a; float h[2][16 + B]; int n, N, w, c; float o[13]; };
static Lm lm; static double lmA[7]; static float lmF[3][16];
EX float *lmP() { return lm.o; }
EX void lmRst() {
  __builtin_memset(&lm, 0, sizeof lm); lm.N = (int)(SR * .1f + .5f);
  auto tn = [](double x) { double y = x * x; return x * (1 + y * (1 / 3. + y * (2 / 15. + y * (17 / 315. + y * 62 / 2835.)))); };
  double k = tn(3.141592653589793 * 1681.974450955533 / SR), q = k / .7071752369554196, V = 1.584864701130855, W = 1.258720930232562, d = 1 / (1 + q + k * k);
  lmA[0] = (V + W * q + k * k) * d; lmA[1] = 2 * (k * k - V) * d; lmA[2] = (V - W * q + k * k) * d; lmA[3] = 2 * (k * k - 1) * d; lmA[4] = (1 - q + k * k) * d;
  k = tn(3.141592653589793 * 38.13547087602444 / SR); q = k / .5003270373238773; d = 1 / (1 + q + k * k); lmA[5] = 2 * (k * k - 1) * d; lmA[6] = (1 - q + k * k) * d;
  double t = 1.1724653045822981e-7; for (int i = 0; i <= LH; i++) { lm.th[i] = t; t *= 1.0232929922807541; } // -70 LUFS y pasos de 0,1
  for (int f = 0; f < 3; f++) { float s = 0; for (int i = 0; i < 16; i++) { float u = i - 7 - (f + 1) * .25f, v = 1 - u * u / 70.f; s += lmF[f][i] = (i & 1 ? -1.f : 1.f) / u * v * v; } for (int i = 0; i < 16; i++) lmF[f][i] /= s; }
}
static void lmAdd(int h, double e) { if (e < lm.th[0]) return; int a = 0, b = LH; while (b - a > 1) { int m = (a + b) >> 1; if (lm.th[m] <= e) a = m; else b = m; } lm.cn[h][a]++; lm.ce[h][a] += e; }
static double lmGate(int h, double k, unsigned &n) { double e = 0, g; n = 0; for (int i = 0; i < LH; i++) { e += lm.ce[h][i]; n += lm.cn[h][i]; } if (!n) return 0; g = e / n * k; e = 0; n = 0; for (int i = 0; i < LH; i++) if (lm.cn[h][i] && lm.ce[h][i] >= g * lm.cn[h][i]) { e += lm.ce[h][i]; n += lm.cn[h][i]; } return h ? g : e / n; }
static void lmBlk() {
  double iN = 1. / lm.N; lm.a.k *= iN; lm.a.l *= iN; lm.a.r *= iN; lm.a.x *= iN; lm.b[lm.w] = lm.a; lm.a = {}; lm.w = (lm.w + 1) % 30; lm.c++;
  double m = 0, s = 0, l = 0, r = 0, x = 0; float t = 0; for (int i = 0; i < 30; i++) { const LmB &b = lm.b[(lm.w + 29 - i) % 30]; s += b.k; t = mx(t, b.tp); if (i < 4) m += b.k; if (i < 3) { l += b.l; r += b.r; x += b.x; } }
  m /= 4; s /= 30; float *o = lm.o; unsigned n; if (lm.c >= 4) { lmAdd(0, m); o[10] = mx(o[10], (float)m); } if (lm.c >= 30) { lmAdd(1, s); o[11] = mx(o[11], (float)s); }
  o[0] = lm.c; o[1] = m; o[2] = s; o[3] = lmGate(0, .1, n); o[5] = mx(o[5], t); o[6] = t; o[7] = l / 3; o[8] = r / 3; o[9] = l * r > 1e-16 ? x / __builtin_sqrt(l * r) : 0;
  double g = lmGate(1, .01, n); o[12] = n; if (n > 1) { unsigned p = (unsigned)((n - 1) * .1 + .5), q = (unsigned)((n - 1) * .95 + .5), u = 0; int a = -1, b = 0; for (int i = 0; i < LH; i++) { if (!lm.cn[1][i] || lm.ce[1][i] < g * lm.cn[1][i]) continue; u += lm.cn[1][i]; if (a < 0 && u > p) a = i; if (u > q) { b = i; break; } } o[4] = (b - a) * .1f; }
}
static void lmRun(const float *L, const float *R) {
  const float *in[2] = {L, R}; const double *A = lmA; float t = lm.a.tp;
  for (int c = 0; c < 2; c++) { // pico real: 4 puntos por muestra, solo donde podría superar al máximo del bloque
    float *h = lm.h[c]; __builtin_memcpy(h + 16, in[c], sizeof(float) * B);
    for (int j = 1; j <= B; j++) { float m = mx(ab(h[j + 7]), ab(h[j + 8])); t = mx(t, m); if (mx(m, mx(ab(h[j + 6]), ab(h[j + 9]))) * 1.6f <= t) continue; for (int f = 0; f < 3; f++) { float s = 0; for (int i = 0; i < 16; i++) s += h[j + i] * lmF[f][i]; t = mx(t, ab(s)); } }
  }
  lm.a.tp = t;
  for (int j = 0; j < B; j++) {
    double e = 0; for (int c = 0; c < 2; c++) { double *z = lm.z[c], x = in[c][j], y = A[0] * x + z[0], w; z[0] = A[1] * x - A[3] * y + z[1]; z[1] = A[2] * x - A[4] * y + 1e-25; w = y + z[2]; z[2] = -2 * y - A[5] * w + z[3]; z[3] = y - A[6] * w; e += w * w; }
    lm.a.k += e; lm.a.l += L[j] * L[j]; lm.a.r += R[j] * R[j]; lm.a.x += L[j] * R[j]; if (++lm.n >= lm.N) { lm.n = 0; lmBlk(); }
  }
  for (int c = 0; c < 2; c++) __builtin_memmove(lm.h[c], lm.h[c] + B, sizeof(float) * 16);
}
static void spTap(int q, const float *L, const float *R) {
  static const float Z[B] = {}; if (!L) L = R = Z; if (!q) lmRun(L, R); if (!spN) { spSeen[q] = 1; return; } float *u = spR[q * 2] + (spW & 8191), *v = spR[q * 2 + 1] + (spW & 8191); spSeen[q] = 1;
  for (int j = 0; j < B; j++) { u[j] = spDet == 0 ? (L[j] + R[j]) * .5f : spDet == 2 ? R[j] : L[j]; v[j] = R[j]; }
  spRun(spS[q * 2], u); if (spDet == 3) spRun(spS[q * 2 + 1], v);
}
static void spEnd() { if (spCh[0] < 0) return; for (int q = 0; q < 2; q++) if (spCh[q] >= 0 && !spSeen[q]) spTap(q, 0, 0); spSeen[0] = spSeen[1] = 0; spW += B; }
#ifdef PULSO_VST
// ---------- varios núcleos ----------
// Cada canal es una tarea: sus notas, lo que recibe, sus efectos y su volumen. Un grupo espera a quienes le envían, y quien
// usa Ducking o compresor con disparo guarda el mismo orden de siempre con ese canal. Por eso el resultado es idéntico con 1 o con 12 hilos.
static void (*par_)(int n, void (*f)(int)) = 0; static double (*rel_)() = 0; static int parF = 0, parOn = 0; static float trab = 0;
struct Ent { int de, k, sig; }; static Ent en_[1 << 16]; static int enN, inH[CN], inT[CN], vh[CN], vT_[CN], vsig[VN], lvl[CN], posO[CN], tar[CN], nTar; static double tP;
static void suma(Ent &e, float *DL, float *DR, int *us) { // lo que un canal le envía a otro
  int i = e.de, k = e.k, d = sd[i][k]; Ch &c = C[i]; if (!c.used) return; float a = sG[i][d], b = a + (sT[i][d] - a) * .2f, h = (b - a) / B; if (ab(b) < 1e-5f) b = 0; sG[i][d] = b; if (!DL || (a == 0 && b == 0)) return;
  if (us && !*us) { for (int j = 0; j < B; j++) DL[j] = DR[j] = 0; *us = 2; }
  if (a == 1 && b == 1) for (int j = 0; j < B; j++) { DL[j] += c.L[j]; DR[j] += c.R[j]; } else for (int j = 0; j < B; j++) { float g = a + h * j; DL[j] += c.L[j] * g; DR[j] += c.R[j] * g; }
}
static void vozC(V &v, double t0) {
  int o = v.t > t0 ? (int)((v.t - t0) * SR + .5) : 0; if (o >= B) o = B - 1; Ch &c = C[v.ch]; int us = c.used;
  float gl[B], gr[B], *cL = c.L, *cR = c.R; const float pn = v.pn; if (pn != 0) for (int j = 0; j < B; j++) { gl[j] = cL[j]; gr[j] = cR[j]; cL[j] = cR[j] = 0; }
  if (v.k == SYN) syn(v, o); else if (v.k == PRI) pri(v, o); else if (v.k == MAR) mar(v, o); else if (v.k == PNO) pno(v, o); else smp(v, o);
  if (pn != 0) { float a = mn(1, 1 - pn), b = mn(1, 1 + pn); for (int j = 0; j < B; j++) { cL[j] = gl[j] + cL[j] * a; cR[j] = gr[j] + cR[j] * b; } }
  c.used = us;
}
static void canal(int i) {
  const double t0 = tP; Ch &c = C[i]; const u32 rg = rs; rs = c.rs; double r0 = rel_ ? rel_() : 0;
  for (int q = vh[i]; q >= 0; q = vsig[q]) vozC(vs_[q], t0);
  for (int e = inH[i]; e >= 0; e = en_[e].sig) suma(en_[e], c.L, c.R, &c.used);
  if (!c.used) { if (c.scn) for (float &x : c.sc) x = 0; c.g = c.gT; c.ga = c.gaT; c.pan = c.pT; for (int k = 0; k < ns[i]; k++) sG[i][sd[i][k]] = sT[i][sd[i][k]]; rs = rg; return; }
  if (vi_[i] && vst_.juntar) vst_.juntar(vi_[i] - 1, c.L, c.R);
    vis = i == scopeCh; if (vis) { tIn = tOut = 0; dkPh = -1; dkG = 1; } for (int f = 0; f < c.nfx; f++) if (c.fx[f].on && c.fx[f].type == SPEC) { if (i == spCh[0] && spAt == f) spTap(0, c.L, c.R); } else if (c.fx[f].on) { vis = i == scopeCh && (visFx < 0 || visFx == f); fx(c.fx[f], c.L, c.R); } smooth(c); if (c.scn) { c.scn = 0; for (int j = 0; j < 16; j++) c.sc[j] = peak2(c.L + j * 8, c.R + j * 8, 8); }
    if (c.det) { // golpes dentro de un audio, sobre todo en graves
      c.det = 0; float k = 1 - ex(-ISR * 6.2831853f * 160), r1 = ex(-ISR / .03f), up = 1 - ex(-ISR / .03f), dn = 1 - ex(-ISR / .12f); for (int j = 0; j < B; j++) {
        float x = (c.L[j] + c.R[j]) * .5f; c.dl1 += (x - c.dl1) * k; c.dl2 += (c.dl1 - c.dl2) * k; float v = ab(c.dl2) + ab(x) * .12f; c.de1 = mx(v, c.de1 * r1); double T = t0 + j * (double)ISR;
        if (c.de1 > c.de2 * 2 + .012f && T - c.trg > .1) { c.trg0 = c.trg; c.trg = T; } c.de2 += (c.de1 - c.de2) * (c.de1 > c.de2 ? up : dn);
      }
    }
    float g0 = c.g * c.ga, p0 = c.pan; c.g += (c.gT - c.g) * .2f; c.ga += (c.gaT - c.ga) * .3f; c.pan += (c.pT - c.pan) * .2f; if (ab(c.g) < 1e-6f) c.g = 0; float dg = (c.g * c.ga - g0) / B, x = c.pan <= 0 ? c.pan + 1 : c.pan, a = sn(x * .25f + .25f), b = sn(x * .25f), pk = 0, pa = 0, pb = 0; (void)p0;
    for (int j = 0; j < B; j++) {
      float g = g0 + dg * j, l = c.L[j], r = c.R[j], y, z; if (c.pan <= 0) { y = l + r * a; z = r * b; } else { y = l * a; z = r + l * b; }
      y *= g; z *= g; c.L[j] = y; c.R[j] = z; pa = mx(pa, ab(y)); pb = mx(pb, ab(z));
    }
    pk = mx(pa, pb); c.pl = mx(c.pl, pa); c.pr = mx(c.pr, pb);
#ifdef PULSO_VST
    if (dl_[i].n) { Dl &q = dl_[i]; for (int j = 0; j < B; j++) { float l = q.b[q.p], r = q.b[q.p + 1]; q.b[q.p] = c.L[j]; q.b[q.p + 1] = c.R[j]; c.L[j] = l; c.R[j] = r; if ((q.p += 2) >= q.n * 2) q.p = 0; } }
#endif
    c.peak = mx(c.peak, pk); c.idle = pk > 1e-5f ? 0 : c.idle + B * ISR;
    if (i == scopeCh) for (int j = 0; j < B; j++) scope[scopeW + j] = (c.L[j] + c.R[j]) * .5f;
    if (i == spCh[0] && spAt < 0) spTap(0, c.L, c.R); if (i == spCh[1]) spTap(1, c.L, c.R);

  c.rs = rs; rs = rg; if (rel_) { float d = (float)(rel_() - r0); c.cost += (d - c.cost) * .2f; }
}
static void canalT(int q) { canal(tar[q]); }
static void repartir(double t0) {
  tP = t0; for (int i = 0; i < nM; i++) { vh[i] = inH[i] = posO[i] = -1; lvl[i] = 0; } enN = 0; for (int q = 0; q < nO; q++) posO[ord_[q]] = q;
  for (V &v : vs) if (v.k) { const int id = (int)(&v - vs_); // el metrónomo y los avisos a los plugins van primero, en orden
    if (v.k == CLK) { int o = v.t > t0 ? (int)((v.t - t0) * SR + .5) : 0; for (; o < B; o++) { v.lf += v.n * ISR; v.e += ISR; kl[o] += sn(v.lf - (int)v.lf) * .35f * ex(-v.e * 117); } if (v.e > .06f || v.bye) v.k = 0; continue; }
    if (v.k == VSN) { int o = v.t > t0 ? (int)((v.t - t0) * SR + .5) : 0; vsn(v, o >= B ? B - 1 : o, t0); continue; }
    if (posO[v.ch] < 0) { vozC(v, t0); continue; } // canal sin salida
    vsig[id] = -1; if (vh[v.ch] < 0) vh[v.ch] = id; else vsig[vT_[v.ch]] = id; vT_[v.ch] = id; }
  vx.muestra = (long long)(t0 * SR + .5); vx.tocando = btOn; if (btOn) { vx.tempo = 15 / bt.sp; vx.ppq = (bt.s + (t0 - bt.t) / bt.sp) * .25; } else vx.tempo = 15 / SPS;
  for (int i = 0; i < nC; i++) if (vi_[i] && C[i].used && vst_.tocar) vst_.tocar(vi_[i] - 1, vx);
  // quién espera a quién
  static int atr[CN]; int nA = 0, top = 0; for (int q = 0; q < nO; q++) { const int i = ord_[q]; Ch &c = C[i]; int des[2 * FN], nd = 0;
    for (int f = 0; f < c.nfx; f++) if (c.fx[f].on && (c.fx[f].type == DUCK || c.fx[f].type == CPX)) { int z = (int)c.fx[f].m[c.fx[f].type == DUCK ? 6 : 8]; if (z < 0 || z >= nM || z == i || posO[z] < 0) continue; if (posO[z] < q) { if (lvl[z] >= lvl[i]) lvl[i] = lvl[z] + 1; } else des[nd++] = z; }
    const int l = lvl[i]; if (l > top) top = l; for (int k = 0; k < nd; k++) if (lvl[des[k]] <= l) lvl[des[k]] = l + 1;
    for (int k = 0; k < ns[i]; k++) { const int d = sd[i][k]; if (d != MASTER && posO[d] <= q) { if (nA < CN) atr[nA++] = i; continue; } if (d != MASTER && lvl[d] <= l) lvl[d] = l + 1; if (enN >= (1 << 16)) continue; en_[enN] = {i, k, -1}; if (inH[d] < 0) inH[d] = enN; else en_[inT[d]].sig = enN; inT[d] = enN++; } }
  static int cab[CN + 2], lis[CN]; for (int l = 0; l <= top + 1; l++) cab[l] = 0; for (int q = 0; q < nO; q++) cab[lvl[ord_[q]] + 1]++; for (int l = 0; l <= top; l++) cab[l + 1] += cab[l]; { static int pu[CN + 2]; for (int l = 0; l <= top; l++) pu[l] = cab[l]; for (int q = 0; q < nO; q++) lis[pu[lvl[ord_[q]]]++] = ord_[q]; }
  float w = 0; for (int l = 0; l <= top; l++) { nTar = 0; float wl = 0;
    for (int q = cab[l]; q < cab[l + 1]; q++) { const int i = lis[q]; if (!C[i].used && vh[i] < 0 && inH[i] < 0) { canal(i); continue; } tar[nTar++] = i; wl += C[i].cost; }
    if (par_ && parOn && nTar > 1 && wl > 1.5e-5f) { // primero lo más pesado: así todos terminan casi a la vez
      for (int a = 1; a < nTar; a++) { const int x = tar[a]; const float cx = C[x].cost; int b = a - 1; while (b >= 0 && C[tar[b]].cost < cx) { tar[b + 1] = tar[b]; b--; } tar[b + 1] = x; }
      par_(nTar, canalT);
    } else for (int q = 0; q < nTar; q++) canal(tar[q]);
    for (int q = 0; q < nTar; q++) w += C[tar[q]].cost; }
  trab += (w - trab) * .05f; const float u = trab / (B * ISR); parOn = parF || (parOn ? u > .06f : u > .12f);
  Ch &M = C[MASTER]; for (int e = inH[MASTER]; e >= 0; e = en_[e].sig) suma(en_[e], M.L, M.R, 0);
  for (int q = 0; q < nA; q++) { const int i = atr[q]; if (q && atr[q - 1] == i) continue; for (int k = 0; k < ns[i]; k++) { const int d = sd[i][k]; if (d != MASTER && posO[d] <= posO[i]) { Ent e = {i, k, -1}; suma(e, 0, 0, 0); } } }
  for (int q = 0; q < nO; q++) { const int i = ord_[q]; if (C[i].used) for (int k = 0; k < ns[i]; k++) if (sG[i][sd[i][k]] == 0 && sT[i][sd[i][k]] == 0) sd[i][k--] = sd[i][--ns[i]]; }
  if (sdu || sdn) slid();
}
#endif
EX void process(double t0) {
  now0 = t0; ramps();
  // en silencio no se calcula nada
  static float still = 0; bool any = evn || rn; for (V &v : vs) any |= v.k != 0; if (!any) for (int i = 0; i < nC; i++) any |= C[i].idle < 2.5f;
  
#ifdef PULSO_VST
  any |= vkn > 0;
#endif
  still = any ? 0 : still + B * ISR; if (still > 5) { for (int j = 0; j < B; j++) oL[j] = oR[j] = 0; scopeW = (scopeW + B) & 4095; spEnd(); return; }
  double end = t0 + B * (double)ISR; int k = 0; if (btW && btN.t < end) { bt = btN; btW = 0; }
  for (int i = 0; i < nC; i++) { Ch &c = C[i]; c.used = 0; }
  // arranca lo que toca en este bloque, en orden
  for (int i = 0; i < evn; i++) { if (!ev[i].on) continue; if (ev[i].t < end) start(ev[i]); else ev[k++] = ev[i]; } evn = k;
  static bool act[CN]; for (int i = 0; i < nC; i++) act[i] = false; for (V &v : vs) if (v.k && v.k != CLK) act[v.ch] = true; // una pasada por las voces, no una por canal
  for (int i = 0; i < nC; i++) { if (i == MASTER) continue; Ch &c = C[i]; bool a = c.idle < 2.5f || act[i];
#ifdef PULSO_VST
    a |= vk_[i] && vi_[i];
#endif
    c.used = a ? 2 : 0; if (a) for (int j = 0; j < B; j++) c.L[j] = c.R[j] = 0; }
  Ch &M = C[MASTER]; for (int j = 0; j < B; j++) M.L[j] = M.R[j] = kl[j] = 0;
  if (sdn) slides(t0); else if (sdu) for (V &v : vs) v.nd = v.ki = 0; sdu = sdn;
#ifdef PULSO_VST
  repartir(t0);
#else
  for (V &v : vs) if (v.k) {
    int o = v.t > t0 ? (int)((v.t - t0) * SR + .5) : 0; if (o >= B) o = B - 1; int us = C[v.ch].used;
    float gl[B], gr[B], *cL = C[v.ch].L, *cR = C[v.ch].R; const float pn = v.k == CLK ? 0 : v.pn; if (pn != 0) for (int j = 0; j < B; j++) { gl[j] = cL[j]; gr[j] = cR[j]; cL[j] = cR[j] = 0; } // solo las notas con paneo propio
    if (v.k == SYN) syn(v, o); else if (v.k == PRI) pri(v, o); 
    else if (v.k == MAR) mar(v, o); else if (v.k == PNO) pno(v, o); else if (v.k == CLK) { for (; o < B; o++) { v.lf += v.n * ISR; v.e += ISR; kl[o] += sn(v.lf - (int)v.lf) * .35f * ex(-v.e * 117); } if (v.e > .06f || v.bye) v.k = 0; } else smp(v, o);
    if (pn != 0) { float a = mn(1, 1 - pn), b = mn(1, 1 + pn); for (int j = 0; j < B; j++) { cL[j] = gl[j] + cL[j] * a; cR[j] = gr[j] + cR[j] * b; } }
    C[v.ch].used = us;
  }
  if (sdu || sdn) slid();
  for (int q = 0; q < nO; q++) {
    int i = ord_[q]; Ch &c = C[i]; if (!c.used) { if (c.scn) for (float &x : c.sc) x = 0; c.g = c.gT; c.ga = c.gaT; c.pan = c.pT; for (int k = 0; k < ns[i]; k++) sG[i][sd[i][k]] = sT[i][sd[i][k]]; continue; }
    vis = i == scopeCh; if (vis) { tIn = tOut = 0; dkPh = -1; dkG = 1; } for (int f = 0; f < c.nfx; f++) if (c.fx[f].on && c.fx[f].type == SPEC) { if (i == spCh[0] && spAt == f) spTap(0, c.L, c.R); } else if (c.fx[f].on) { vis = i == scopeCh && (visFx < 0 || visFx == f); fx(c.fx[f], c.L, c.R); } smooth(c); if (c.scn) { c.scn = 0; for (int j = 0; j < 16; j++) c.sc[j] = peak2(c.L + j * 8, c.R + j * 8, 8); }
    if (c.det) { // golpes dentro de un audio, sobre todo en graves
      c.det = 0; float k = 1 - ex(-ISR * 6.2831853f * 160), r1 = ex(-ISR / .03f), up = 1 - ex(-ISR / .03f), dn = 1 - ex(-ISR / .12f); for (int j = 0; j < B; j++) {
        float x = (c.L[j] + c.R[j]) * .5f; c.dl1 += (x - c.dl1) * k; c.dl2 += (c.dl1 - c.dl2) * k; float v = ab(c.dl2) + ab(x) * .12f; c.de1 = mx(v, c.de1 * r1); double T = t0 + j * (double)ISR;
        if (c.de1 > c.de2 * 2 + .012f && T - c.trg > .1) { c.trg0 = c.trg; c.trg = T; } c.de2 += (c.de1 - c.de2) * (c.de1 > c.de2 ? up : dn);
      }
    }
    float g0 = c.g * c.ga, p0 = c.pan; c.g += (c.gT - c.g) * .2f; c.ga += (c.gaT - c.ga) * .3f; c.pan += (c.pT - c.pan) * .2f; if (ab(c.g) < 1e-6f) c.g = 0; float dg = (c.g * c.ga - g0) / B, x = c.pan <= 0 ? c.pan + 1 : c.pan, a = sn(x * .25f + .25f), b = sn(x * .25f), pk = 0, pa = 0, pb = 0; (void)p0;
    for (int j = 0; j < B; j++) {
      float g = g0 + dg * j, l = c.L[j], r = c.R[j], y, z; if (c.pan <= 0) { y = l + r * a; z = r * b; } else { y = l * a; z = r + l * b; }
      y *= g; z *= g; c.L[j] = y; c.R[j] = z; pa = mx(pa, ab(y)); pb = mx(pb, ab(z));
    }
    pk = mx(pa, pb); c.pl = mx(c.pl, pa); c.pr = mx(c.pr, pb);
    for (int k = 0; k < ns[i]; k++) {
      int d = sd[i][k]; float a = sG[i][d], b = a + (sT[i][d] - a) * .2f, h = (b - a) / B; if (ab(b) < 1e-5f) b = 0; sG[i][d] = b; if (a == 0 && b == 0) { if (sT[i][d] == 0) sd[i][k--] = sd[i][--ns[i]]; continue; }
      Ch &D = C[d]; if (d != MASTER && !D.used) { for (int j = 0; j < B; j++) D.L[j] = D.R[j] = 0; D.used = 2; }
      if (a == 1 && b == 1) for (int j = 0; j < B; j++) { D.L[j] += c.L[j]; D.R[j] += c.R[j]; } else for (int j = 0; j < B; j++) { float g = a + h * j; D.L[j] += c.L[j] * g; D.R[j] += c.R[j] * g; }
    }
    c.peak = mx(c.peak, pk); c.idle = pk > 1e-5f ? 0 : c.idle + B * ISR;
    if (i == scopeCh) for (int j = 0; j < B; j++) scope[scopeW + j] = (c.L[j] + c.R[j]) * .5f;
    if (i == spCh[0] && spAt < 0) spTap(0, c.L, c.R); if (i == spCh[1]) spTap(1, c.L, c.R);
  }
#endif
  if (scopeCh >= 0 && scopeCh != MASTER && !C[scopeCh].used) for (int j = 0; j < B; j++) scope[scopeW + j] = 0;
  static float own = 1; int lf = M.nfx - 1; while (lf >= 0 && (!M.fx[lf].on || M.fx[lf].type == NIV || M.fx[lf].type == SPEC)) lf--; int lt = lf < 0 ? 0 : M.fx[lf].type; bool cap = raw_ || lt == LIM || lt == CLIP || (lt == CPX && M.fx[lf].m[6] <= 0);
  float g0 = M.g * M.ga * own; M.g += (M.gT - M.g) * .2f; M.ga += (M.gaT - M.ga) * .3f; own += ((cap && !raw_ ? 1.345f : 1) - own) * .2f; float dg = (M.g * M.ga * own - g0) / B, pk = 0, pa = 0, pb = 0; for (int j = 0; j < B; j++) { float g = g0 + dg * j; M.L[j] *= g; M.R[j] *= g; }
  vis = scopeCh == MASTER; if (vis) { tIn = tOut = 0; dkPh = -1; dkG = 1; }
  for (int f = 0; f < M.nfx; f++) if (M.fx[f].on && M.fx[f].type == SPEC) { if (spCh[0] == MASTER && spAt == f) spTap(0, M.L, M.R); } else if (M.fx[f].on) { vis = scopeCh == MASTER && (visFx < 0 || visFx == f); fx(M.fx[f], M.L, M.R); } smooth(M);
  if (!cap) comp(M.L, M.R, cs, cm, cw, -10, 8, 8, .004f, .16f, .735f);
  for (int j = 0; j < B; j++) { float l = M.L[j] + kl[j], r = M.R[j] + kl[j]; pa = mx(pa, ab(l)); pb = mx(pb, ab(r)); if (raw_) {} else if (cap) { l = cl(l, -1, 1); r = cl(r, -1, 1); } else { if (ab(l) > .9f) l = (l > 0 ? 1 : -1) * (.9f + .1f * th((ab(l) - .9f) * 10)); if (ab(r) > .9f) r = (r > 0 ? 1 : -1) * (.9f + .1f * th((ab(r) - .9f) * 10)); } oL[j] = l; oR[j] = r; if (scopeCh == MASTER) scope[scopeW + j] = (l + r) * .5f; }
  if (spCh[0] == MASTER && spAt < 0) spTap(0, oL, oR); if (spCh[1] == MASTER) spTap(1, oL, oR);
  spEnd(); scopeW = (scopeW + B) & 4095;
  pk = mx(pa, pb); M.pl = mx(M.pl, pa); M.pr = mx(M.pr, pb); M.peak = mx(M.peak, pk);
}
