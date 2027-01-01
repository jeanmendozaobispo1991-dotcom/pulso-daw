// Traductor de órdenes de la interfaz al motor, en C++ nativo. Hace lo mismo que la clase Host de la app.
#pragma once
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#include "motor.cpp"

// Un mensaje viaja como árbol compacto: 0 número (f64), 1 int16[], 2 float[], 3 lista, 4 vacío, 5 texto
struct Val {
  int t = 4, n = 0; double d = 0; bool mio = false; /* memoria ya reservada con malloc: el motor se la queda */ const void *p = nullptr; std::vector<Val> a; std::string s;
  float f() const { return (float)d; } int i() const { return (int)d; }
  bool si() const { return t != 4 && !(t == 0 && d == 0); }
  int len() const { return t == 3 ? (int)a.size() : n; }
  float at(int i) const { return t == 3 ? a[i].f() : t == 2 ? ((const float *)p)[i] : t == 1 ? ((const int16_t *)p)[i] : 0; }
};
struct Lector {
  const uint8_t *p, *e; bool mal = false;
  template <class T> T u() { T v{}; if (e - p < (ptrdiff_t)sizeof v) { mal = true; return v; } memcpy(&v, p, sizeof v); p += sizeof v; return v; }
  Val val(int hondo = 0) {
    Val v; if (mal || hondo > 6) { mal = true; return v; } v.t = u<uint8_t>();
    if (v.t == 0) v.d = u<double>();
    else if (v.t == 1 || v.t == 2) { uint32_t n = u<uint32_t>(); size_t z = v.t == 1 ? 2 : 4; while ((uintptr_t)p % 4 && p < e) p++; if ((size_t)(e - p) < n * z) { mal = true; return v; } v.n = n; v.p = p; p += n * z; }
    else if (v.t == 3) { uint32_t n = u<uint32_t>(); if (n > 1u << 20) { mal = true; return v; } v.a.reserve(n); for (uint32_t i = 0; i < n && !mal; i++) v.a.push_back(val(hondo + 1)); }
    else if (v.t == 5) { uint32_t n = u<uint32_t>(); if ((size_t)(e - p) < n) { mal = true; return v; } v.s.assign((const char *)p, n); p += n; }
    return v;
  }
};

struct Huesped {
  struct Am { int c, k, a, b; }; struct Fxm { int t = 0; float *p = nullptr; };
  std::vector<Am> am; std::map<int, short *> sl; std::map<int, float *> wt; std::vector<Fxm> fx[CN];
  std::vector<void *> basura; // lo grande se libera fuera del hilo de audio
  bool sp = false, sp3 = false, lm = false; int spn = 1, vf = -1, sn = 512; uint32_t sw = 0; double nb = 0; float ln = 0;
  Huesped(float sr, int voces) { init(sr); voz(voces); }
  // como recién abierto, sin volver a calcular tablas
  void limpiar() {
    hush(); rtClear(); raw(0); setScope(-1, -1); spSet(-1, -1, 0, 3, 31, 1); sp = lm = false; vf = -1; sn = 1; am.clear();
    for (int c = 0; c < nM; c++) { efectos(c, Val{3}); chreset(c); gaSet(c, 1); vsti(c, -1); vstk(c, 0); if (dl_[c].b) { basura.push_back(dl_[c].b); dl_[c] = {nullptr, 0, 0}; } chset(c, c == MASTER ? 1.f : 0.f, 0, 1); }
    nM = 64; nC = MASTER; while (!sl.empty()) quitar(sl.begin()->first);
  }
  void correr(double t) { process(t); nb++; }
  void quitar(int i) { auto q = sl.find(i); if (q == sl.end()) return; slot(i, nullptr, 0, 1, 1); basura.push_back(q->second); sl.erase(q); }
  void efectos(int i, const Val &a) {
    auto &o = fx[i]; if ((int)o.size() < a.len()) o.resize(a.len());
    for (int j = 0; j < a.len(); j++) {
      const Val &f = a.a[j]; int ty = f.a[0].i(); bool w = o[j].t != ty; if (w) { free(o[j].p); int n = fxsize(ty); o[j] = {ty, n ? (float *)calloc(1, n) : nullptr}; }
      std::vector<float> v(f.len() > 2 ? f.len() - 2 : 0); for (size_t k = 0; k < v.size(); k++) v[k] = f.a[k + 2].f();
      if (!w) for (auto &q : am) if (q.c == i && q.k == 3 && q.a == j && q.b < (int)v.size()) v[q.b] = fxp(i, j)[q.b]; // lo automatizado conserva su valor
      auto g = [&](size_t k) { return k < v.size() ? v[k] : 0; }; setFx(i, j, ty, f.a[1].i(), o[j].p, w, g(0), g(1), g(2), 0);
      if (ty > 7 && o[j].p) { float z[48] = {}; for (size_t k = 0; k < v.size() && k < 48; k++) z[k] = v[k]; memcpy(o[j].p, z, sizeof z); if (w) memcpy(o[j].p + 48, z, sizeof z); }
    }
    setN(i, a.len()); for (size_t j = a.len(); j < o.size(); j++) free(o[j].p); o.resize(a.len());
  }
  void msg(const Val &m) {
    const std::string &k = m.a[0].s; auto N = [&](int i) { return i + 1 < m.len() ? m.a[i + 1].d : 0; }; auto I = [&](int i) { return (int)N(i); }; auto F = [&](int i) { return (float)N(i); }; auto V = [&](int i) -> const Val & { static Val nada; return i + 1 < m.len() ? m.a[i + 1] : nada; };
    if (k == "ev") post(I(0), I(1), I(2), I(3), I(4), N(5), F(6), F(7), F(8), F(9));
    else if (k == "fd") fade(F(0), F(1), F(2));
    else if (k == "off") noteOff(I(0), N(1));
    else if (k == "ra" && I(3) == 5) { const int o = I(4), id = (int)(uint32_t)(int64_t)N(5); if (F(6) == F(7)) post(10, 0, o, id, 0, N(0), F(6), 0, 0, 0); else for (int q = 0; q < 4; q++) post(10, 0, o, id, 0, N(0) + N(1) * q / 4, F(6) + (F(7) - F(6)) * (q + 1) / 4, 0, 0, 0); } // automatización de un plugin
    else if (k == "ra") ramp(N(0), F(1), I(2), I(3), I(4), I(5), F(6), F(7));
    else if (k == "np") nextPan(F(0)); else if (k == "qx") quita(I(0)); else if (k == "sl") slide(I(0), N(1), F(2), F(3)); else if (k == "bt") beat(N(0), N(1), N(2)); else if (k == "hush") hush(); else if (k == "sps") setSps(F(0)); else if (k == "cut") cut(I(0));
    else if (k == "g") { bool u = false; for (auto &q : am) u |= q.c == I(0) && q.k == 1; chset(I(0), F(1), u ? gp(I(0))[2] : F(2), I(3)); }
    else if (k == "rt") { rtClear(); for (int j = 0; j < V(0).len(); j++) rtOrd((int)V(0).at(j)); for (auto &q : V(1).a) rtSet(q.a[0].i(), q.a[1].i(), q.a[2].f()); }
    else if (k == "am") { for (auto &q : am) if (!q.k) gaSet(q.c, 1); am.clear(); for (auto &q : V(0).a) { auto z = [&](int j) { return j < q.len() ? q.a[j].i() : 0; }; am.push_back({z(0), z(1), z(2), z(3)}); } }
    else if (k == "p" || k == "p2") { bool d = k == "p2"; float *o = d ? chq(I(0)) : chp(I(0)); int n = V(1).len(); if (n > (d ? 200 : 24)) n = d ? 200 : 24; for (int j = 0; j < n; j++) { bool au = false; for (auto &q : am) au |= q.c == I(0) && q.k == (d ? 4 : 2) && q.a == j; if (!au) o[j] = V(1).at(j); } }
    else if (k == "slot") { quitar(I(0)); const Val &a = V(1); if (a.t != 1) return; short *p; if (a.mio) p = (short *)a.p; else { p = (short *)malloc(a.n * 2 + 2); if (!p) return; memcpy(p, a.p, a.n * 2); } sl[I(0)] = p; slot(I(0), p, I(2), I(3), F(4)); }
    else if (k == "un") quitar(I(0));
    else if (k == "wt") { if (!wt.count(I(0)) && V(1).t == 2) { float *p = (float *)malloc(V(1).n * 4 + 16); memcpy(p, V(1).p, V(1).n * 4); wt[I(0)] = p; wtab(I(0), p); } }
    else if (k == "rs") { efectos(I(0), Val{3}); chreset(I(0)); }
    else if (k == "fx") efectos(I(0), V(1));
    else if (k == "fm") { auto &o = fx[I(0)]; int a = I(1), b = I(2); if (a >= (int)o.size() || b >= (int)o.size()) return; fxmove(I(0), a, b); auto q = o[a]; o.erase(o.begin() + a); o.insert(o.begin() + b, q); for (auto &z : am) if (z.c == I(0) && z.k == 3) z.a = z.a == a ? b : a < b && z.a > a && z.a <= b ? z.a - 1 : a > b && z.a >= b && z.a < a ? z.a + 1 : z.a; }
    else if (k == "vi") vsti(I(0), I(1));
    else if (k == "vk") vstk(I(0), I(1));
    else if (k == "dl") { Dl &q = dl_[I(0)]; int n = I(1) < 0 ? 0 : I(1) > 192000 ? 192000 : I(1); if (n != q.n) { basura.push_back(q.b); q.b = n ? (float *)calloc(n * 2, 4) : nullptr; q.p = 0; q.n = q.b ? n : 0; } } else if (k == "vp") post(10, 0, I(0), (int)(uint32_t)(int64_t)N(1), 0, N(2), F(3), 0, 0, 0);
    else if (k == "lm") { lmRst(); ln = 0; }
    else if (k == "sc") { setScope(I(0), m.len() > 3 ? I(2) : -1); vf = I(0) < 0 ? -1 : m.len() > 3 ? I(2) : -1; sn = I(0) < 0 ? 1 : I(1); }
    else if (k == "sp") { bool x = m.len() > 8 && m.a[8].si(); sp = I(0) >= 0 && !x; spn = I(1) < 0 ? 1 : 2; sp3 = I(2) == 3; lm = I(0) >= 0; if (m.len() > 9 && m.a[9].si()) { lmRst(); ln = 0; } if (V(4).t == 2 || V(4).t == 3) { float *o = spC(); for (int j = 0; j < V(4).len() && j < 135; j++) o[j] = V(4).at(j); }
      float tau = m.len() > 6 ? m.a[6].f() : 0; spSet(I(0), I(1), I(2), I(3), x ? 0 : I(3) == 6 ? 63 : 31, tau != 0 ? tau : 1); spPosFx(I(0) < 0 ? -1 : m.len() > 7 && m.a[7].t != 4 ? m.a[7].i() : -1); sw = spPos(); } else if (k == "raw") raw(I(0));
  }

  // lo que ve la pantalla: niveles, onda y espectro, en el mismo formato que en la app
  template <class S> void medidas(S &o) {
    o.lista(9); const int NC = nM; static float p[CN * 3]; for (int i = 0; i < NC; i++) { p[i] = peak(i); p[NC + i] = peakL(i); p[NC * 2 + i] = peakR(i); } o.floats(p, NC * 3);
    int N = sn < 1 ? 1 : sn > 4096 ? 4096 : sn; static float w[4096]; float *r = scopeP(); uint32_t b = (uint32_t)(int64_t)(nb * B) + 4096 - N; for (int i = 0; i < N; i++) w[i] = r[(b + i) & 4095]; o.floats(w, N);
    o.num(voices()); o.lista(2); o.num(tunIn()); o.num(tunOut()); o.lista(2); o.num(duckP()); o.num(duckG());
    if (vf == -1) o.nada(); else { o.lista(3); o.num(histW()); o.floats(histP(), 96); o.floats(bandP(), 6); }
    if (vf == -2) { o.floats(marP(), 10); for (int i = 6; i < 10; i++) marP()[i] = 0; } else o.nada();
    if (!sp) o.nada(); else {
      uint32_t e = spPos(), n = e - sw; if (n > 8064) n = 8064; sw = e; int h2 = sp3 ? 2 : 1; o.lista(spn * h2); static float c[8064];
      for (int q = 0; q < spn; q++) for (int h = 0; h < h2; h++) { int i = q * 2 + h; float *r2 = spRing(i), *k = spPk(i); for (uint32_t j = 0; j < n; j++) c[j] = r2[(e - n + j) & 8191]; o.lista(3); o.floats(c, n); o.floats(spMs(i), 66); o.floats(k, 66); memset(k, 0, 66 * 4); } }
    float *l = lmP(); if (!lm || l[0] == ln) o.nada(); else { ln = l[0]; o.floats(l, 13); }
  }
};
