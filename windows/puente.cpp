#include "puente.h"
#define PULSO_VST 1
#include "nativo.h"
#include "hilos.h"
#include <atomic>
#include <memory>
#include <mutex>
#include <thread>
#include <chrono>
typedef std::atomic<uint32_t> A32;
struct Orden { std::vector<uint8_t> b; Val v; }; // los números y textos viven en b
struct Sal { // escribe en la tubería de medidas; si no cabe, esa medida se descarta
  uint8_t *m; uint32_t w, fin; bool mal = false;
  void b(const void *p, uint32_t n) { if (mal || fin - w < n || fin - w > MED) { mal = true; return; } uint32_t o = w & (MED - 1), a = MED - o < n ? MED - o : n; memcpy(m + o, p, a); memcpy(m, (const uint8_t *)p + a, n - a); w += n; }
  void u8(uint8_t x) { b(&x, 1); } void u32_(uint32_t x) { b(&x, 4); }
  void num(double x) { u8(0); b(&x, 8); } void nada() { u8(4); } void lista(uint32_t n) { u8(3); u32_(n); }
  void floats(const float *p, uint32_t n) { u8(2); u32_(n); while (w & 3) u8(0); b(p, n * 4); }
};
struct Puente {
  uint8_t *m; Huesped h; float sr; A32 *I; std::atomic<double> *hora;
  std::vector<uint8_t> parte; uint32_t falta = 0; bool cab = true; std::mutex mo, mp; // mo: entrega de órdenes, mp: lectura de la tubería
  std::vector<std::unique_ptr<Orden>> lis, hechas; std::vector<void *> bas; bool rein = false; std::atomic<bool> fue{false}; std::mutex mm; double t0 = 0; bool viva = true; // fue: exportando, el motor corre en el hilo de preparación
  float cola[B * 2]; int nc = 0; double t = 0; int k = 0, calla = 0; float *g = nullptr; size_t gm = 0, *gn = nullptr;
  Puente(uint8_t *mem, float s, int v) : m(mem), h(s, v), sr(s), I((A32 *)mem), hora((std::atomic<double> *)mem + F_HORA) {}
};
Puente *pu_nuevo(uint8_t *mem, float sr, int voces) {
  hilos_iniciar(0); par_ = hilos_par; rel_ = hilos_reloj;
  memset(mem, 0, CAB); Puente *p = new Puente(mem, sr, voces); p->I[I_ORD] = ORD; p->I[I_MED] = MED; p->I[I_SR] = (uint32_t)sr; p->I[I_MODO] = 1; p->I[I_NUC] = hilos_total(); p->lis.reserve(256); p->hechas.reserve(256); p->h.basura.reserve(1024); return p;
}
void pu_reinicio(Puente *p) { std::lock_guard<std::mutex> a(p->mp), b(p->mo); p->I[I_OW] = 0; p->I[I_OR] = 0; p->I[I_MR] = p->I[I_MW].load(); p->parte.clear(); p->falta = 0; p->cab = true; p->rein = true; for (auto &o : p->lis) p->hechas.push_back(std::move(o)); p->lis.clear(); }
static void soltar(Puente *p) { // libera lo que el audio ya no usa
  std::vector<std::unique_ptr<Orden>> h; std::vector<void *> b; { std::lock_guard<std::mutex> a(p->mo); h.swap(p->hechas); p->hechas.reserve(256); b.swap(p->bas); } for (void *q : b) free(q);
}
static bool envio(Puente *p, const char *q, const float *a, uint32_t n) { // manda un resultado y espera a que haya lugar
  for (int i = 0; i < 5000; i++) { uint32_t w = p->I[I_MW].load(std::memory_order_relaxed), rd = p->I[I_MR].load(std::memory_order_acquire); Sal s{p->m + CAB + ORD, w + 4, rd + MED}; s.lista(2); s.u8(5); s.u32_(1); s.b(q, 1); s.floats(a, n); while (!s.mal && (s.w & 3)) s.u8(0); if (!s.mal) { uint32_t f = s.w; s.w = w; s.u32_(f - w - 4); p->I[I_MW].store(f, std::memory_order_release); return true; } std::this_thread::sleep_for(std::chrono::milliseconds(2)); } return false; }
static void fuera(Puente *p, const Val &x) {
  const std::string &k = x.a[0].s; if (k == "fuera") { p->h.limpiar(); p->nc = 0; if (x.a[1].i()) { p->t0 = p->t; p->t = 0; vTope(VN); parF = 1; } else { p->t = p->t0; parF = 0; } }
  else if (k == "lmq") envio(p, "l", lmP(), 13);
  else for (int n = x.a[1].i(), i = 0; i < n && p->viva;) { static float a[64 * B * 2]; int c = n - i < 64 ? n - i : 64; for (int q = 0; q < c; q++) { p->h.correr(p->t); p->t += B / (double)p->sr; float *l = outL(), *r = outR(), *o = a + q * B * 2; for (int j = 0; j < B; j++) { o[j * 2] = l[j]; o[j * 2 + 1] = r[j]; } } i += c; hilos_soltar(); p->viva = envio(p, "a", a, c * B * 2); }
}
static void ordenes(Puente *p) {
  std::unique_lock<std::mutex> l(p->mo, std::try_to_lock); if (!l) return; // si justo se está entregando algo, se toma en la vuelta siguiente
  if (p->rein) { p->rein = false; p->h.limpiar(); }
  for (auto &o : p->lis) { for (auto &x : o->v.a) if (x.t == 3 && x.len() && x.a[0].t == 5) { const std::string &k = x.a[0].s; if (k == "ini") p->h.limpiar(); else if (k == "run" || k == "fuera" || k == "lmq") fuera(p, x); else p->h.msg(x); } p->hechas.push_back(std::move(o)); } p->lis.clear();
  for (void *q : p->h.basura) p->bas.push_back(q); p->h.basura.clear();
}
bool pu_bombear(Puente *p) {
  soltar(p); std::lock_guard<std::mutex> z(p->mp); uint32_t w = p->I[I_OW].load(std::memory_order_acquire), r = p->I[I_OR].load(std::memory_order_relaxed); if (w == r) return false; if (w - r > ORD) return false;
  const uint8_t *m = p->m + CAB;
  while (w != r) {
    if (p->cab) { if (w - r < 4) break; memcpy(&p->falta, m + (r & (ORD - 1)), 4); r += 4; p->cab = false; p->parte.clear(); if (p->falta > 1u << 30) p->falta = 0; p->parte.reserve(p->falta); }
    uint32_t o = r & (ORD - 1), n = w - r; if (n > p->falta) n = p->falta; if (n > ORD - o) n = ORD - o; p->parte.insert(p->parte.end(), m + o, m + o + n); r += n; p->falta -= n; p->I[I_OR].store(r, std::memory_order_release);
    if (!p->falta) { p->cab = true; auto q = std::make_unique<Orden>(); q->b.swap(p->parte); Lector l{q->b.data(), q->b.data() + q->b.size()}; q->v = l.val();
      if (l.mal || q->v.t != 3) continue;
      for (auto &x : q->v.a) if (x.t == 3 && x.len() > 2 && x.a[0].s == "slot" && x.a[2].t == 1) { Val &a = x.a[2]; void *c = malloc(a.n * 2 + 2); if (c) memcpy(c, a.p, a.n * 2); a.p = c; a.mio = c != nullptr; if (!c) a.t = 4; }
      bool f0 = false; for (auto &x : q->v.a) if (x.t == 3 && x.len() > 1 && x.a[0].s == "fuera") { if (x.a[1].i()) { p->fue = true; p->viva = true; } else f0 = true; }
      { std::lock_guard<std::mutex> c(p->mo); p->lis.push_back(std::move(q)); } if (p->fue) { std::lock_guard<std::mutex> c(p->mm); ordenes(p); if (f0) p->fue = false; } }
  }
  p->I[I_OR].store(r, std::memory_order_release); return true;
}
void pu_grabar(Puente *p, float *a, size_t max, size_t *n) { p->g = a; p->gm = max; p->gn = n; }
void pu_audio(Puente *p, float *lr, int n) {
  std::unique_lock<std::mutex> z(p->mm, std::try_to_lock); if (!z || p->fue) { memset(lr, 0, n * 8); return; }
  ordenes(p);
  while (n > 0) {
    if (!p->nc) {
      p->h.correr(p->t); p->t += B / (double)p->sr; p->hora->store(p->t, std::memory_order_release); float *l = outL(), *r = outR(); for (int i = 0; i < B; i++) { p->cola[i * 2] = l[i]; p->cola[i * 2 + 1] = r[i]; } p->nc = B;
      if (++p->k % 14 == 0) { p->calla = voices() || vkn ? 0 : p->calla + 1; if (p->calla < 130) { // medidas unas 25 veces por segundo
          uint32_t w = p->I[I_MW].load(std::memory_order_relaxed), rd = p->I[I_MR].load(std::memory_order_acquire); Sal s{p->m + CAB + ORD, w + 4, rd + MED}; p->h.medidas(s); while (!s.mal && (s.w & 3)) s.u8(0);
          if (!s.mal) { uint32_t fin = s.w, z = fin - w - 4; s.w = w; s.u32_(z); p->I[I_MW].store(fin, std::memory_order_release); } } }
    }
    int c = p->nc < n ? p->nc : n; memcpy(lr, p->cola + (B - p->nc) * 2, c * 8); if (p->g) for (int i = 0; i < c * 2 && *p->gn < p->gm; i++) p->g[(*p->gn)++] = lr[i]; lr += c * 2; n -= c; p->nc -= c;
  }
  hilos_soltar();
}
double pu_hora(Puente *p) { return p->t - p->nc / (double)p->sr; }
void pu_vst(const VGan &g) { vst_ = g; }
// si el equipo no alcanza, se sueltan las notas más viejas (primero las que ya se estaban apagando) en vez de cortar el sonido
void pu_tope(double c, double u) { static int tp = VN; if (c > .86 || u > 1.3) { int v = vivas(); tp = (v < tp ? v : tp) - (c > 1 ? 12 : 3); if (tp < 96) tp = 96; if (c > .95 && v > tp) sueltaV(c > 1.1 ? 4 : 1); } else if (c < .74 && tp < VN) tp += tp < 256 ? 1 : 3; vTope(tp); }
