// Entrada y salida de sonido de Pulso en Windows (WASAPI). Usa el equipo elegido; si lo desconectan, pasa a los parlantes y vuelve solo.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <shellapi.h>
#include <xmmintrin.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <deque>
#include <mutex>
#include <vector>
#include "audio.h"
#include "puente.h"
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif
using std::wstring; typedef std::atomic<uint32_t> A32;
template <class T> struct P { T *p = nullptr; ~P() { if (p) p->Release(); } T *operator->() { return p; } T **operator&() { return &p; } explicit operator bool() { return p; } void soltar() { if (p) p->Release(); p = nullptr; } };
static const GUID kEnum = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, kFloat = {3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}}, kPcm = {1, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
static const GUID gDev = {0xa45c254e, 0xdf1c, 0x4efd, {0x80, 0x20, 0x67, 0xd1, 0x46, 0xa8, 0x50, 0xe0}};
static const PROPERTYKEY kDesc = {gDev, 2}, kTipo = {gDev, 24}, kEquipo = {{0x026e516e, 0xb814, 0x414b, {0x83, 0xcd, 0x85, 0x6d, 0x6f, 0xef, 0x48, 0x22}}, 2}, kForma = {{0xf19f064d, 0x082c, 0x4e27, {0xbc, 0x73, 0x68, 0x82, 0xa1, 0xbb, 0x8e, 0x4c}}, 0};

struct Cfg { wstring id; int par = 0, buf = 0, excl = 0, sr = 0; }; // id vacío: la salida de Windows
static std::mutex mc; static Cfg cfg; static wstring entId = L"-"; static int entMon = 0, entA = 0, entB = 0; // mc protege esto
static Puente *pu; static A32 *I; static std::atomic<bool> fin{false}, cambio{false}, cambioE{false}, respaldo{false}, conExcl{false}, exNo{false} /* el equipo abrió en exclusivo pero no pide sonido */; static HANDLE ev, evE, h1, h2, h3; static int SRm = 48000; static std::vector<float> gra; static size_t ngra = 0; static char via[96] = "sin abrir";
static HWND vent; static wstring dir; static void (*pag)(const wstring &);
static std::atomic<double> desf{0}; static std::atomic<bool> hayDesf{false}; // hora del motor menos hora de la PC, para lo que suena en este instante
static void avisar(int k) { if (vent) PostMessageW(vent, WM_AUD, k, 0); }

static LONGLONG ahora() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; } static double porTic() { static double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / f.QuadPart; }(); return k; }
double audio_hora() { return hayDesf ? ahora() * porTic() + desf : 0; }

struct Aviso : IMMNotificationClient { // conectaron o quitaron un equipo, o cambió el predeterminado de Windows
  ULONG STDMETHODCALLTYPE AddRef() override { return 1; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void **o) override { if (i == __uuidof(IUnknown) || i == __uuidof(IMMNotificationClient)) { *o = this; return S_OK; } *o = nullptr; return E_NOINTERFACE; }
  void mira(LPCWSTR d) { { std::lock_guard<std::mutex> l(mc); if (d && cfg.id == d) { cambio = true; SetEvent(ev); } if (d && entId == d) { cambioE = true; SetEvent(evE); } } avisar(0); }
  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override { if (r != eMultimedia) return S_OK; std::lock_guard<std::mutex> l(mc); if (f == eRender && (cfg.id.empty() || respaldo)) { cambio = true; SetEvent(ev); } if (f == eCapture && entId.empty()) { cambioE = true; SetEvent(evE); } avisar(0); return S_OK; }
  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR d) override { mira(d); return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR d) override { mira(d); return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR d, DWORD) override { mira(d); return S_OK; } HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
static bool esFloat(const WAVEFORMATEX *w) { return w->wBitsPerSample == 32 && (w->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE && ((const WAVEFORMATEXTENSIBLE *)w)->SubFormat == kFloat)); }
static WAVEFORMATEXTENSIBLE forma(int ch, int sr, int bits, int val, bool fl, DWORD masc) { WAVEFORMATEXTENSIBLE f = {}; f.Format = {WAVE_FORMAT_EXTENSIBLE, (WORD)ch, (DWORD)sr, (DWORD)(sr * ch * bits / 8), (WORD)(ch * bits / 8), (WORD)bits, 22}; f.Samples.wValidBitsPerSample = (WORD)val; f.dwChannelMask = masc ? masc : ch == 1 ? 4 : ch == 2 ? 3 : 0; f.SubFormat = fl ? kFloat : kPcm; return f; }
static DWORD mascara(const WAVEFORMATEX *w) { return w->wFormatTag == WAVE_FORMAT_EXTENSIBLE ? ((const WAVEFORMATEXTENSIBLE *)w)->dwChannelMask : 0; }
static HRESULT activar(IMMDevice *d, IAudioClient **c) { return d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)c); }
static bool enumerador(P<IMMDeviceEnumerator> &e) { return SUCCEEDED(CoCreateInstance(kEnum, nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&e)); }
static bool equipo(IMMDeviceEnumerator *e, const wstring &id, EDataFlow f, IMMDevice **d) { DWORD s = 0; if (!id.empty() && SUCCEEDED(e->GetDevice(id.c_str(), d))) { if (SUCCEEDED((*d)->GetState(&s)) && s == DEVICE_STATE_ACTIVE) return true; (*d)->Release(); *d = nullptr; } return false; }

int audio_frecuencia() {
  Cfg g; { std::lock_guard<std::mutex> l(mc); g = cfg; } if (g.sr == 44100 || g.sr == 48000 || g.sr == 96000) return g.sr;
  P<IMMDeviceEnumerator> e; P<IMMDevice> d; P<IAudioClient> c; WAVEFORMATEX *w = nullptr; int r = 48000;
  if (enumerador(e) && (equipo(e.p, g.id, eRender, &d) || SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d))) && SUCCEEDED(activar(d.p, &c)) && SUCCEEDED(c->GetMixFormat(&w))) r = w->nSamplesPerSec;
  if (w) CoTaskMemFree(w); return r < 44100 ? 44100 : r > 96000 ? 48000 : r; // salidas a 192 kHz: Windows convierte, no se gasta de más
}

// ---- lo que se suma a la salida: oírse mientras se graba, el sonido de prueba y el golpe para medir el cable
static float anillo[1 << 15]; static std::atomic<uint32_t> anW{0}, anR{0}, anP{480}; static std::atomic<bool> monit{false}; static bool monO = false; // cuadros estéreo: 16384
static std::atomic<int> tono{0}, cable{0}; static double cableT = 0; static float golpe[512];
static void sumar(float *b, int n) {
  if (monit) { uint32_t w = anW.load(std::memory_order_acquire), r = anR.load(std::memory_order_relaxed), av = w - r, lim = n + anP * 2; if (av > lim) { r = w - lim; av = lim; } if (!monO && av >= (uint32_t)n) monO = true; if (monO && av < (uint32_t)n) monO = false;
    if (monO) { for (int i = 0; i < n; i++, r++) { b[i * 2] += anillo[(r & 16383) * 2]; b[i * 2 + 1] += anillo[(r & 16383) * 2 + 1]; } } anR.store(r, std::memory_order_release); }
  if (int t = tono) { for (int i = 0; i < n && t; i++, t--) { int k = SRm - t, m = SRm / 2, q = k % m; double a = q < m * .8 ? .22 * std::fmin(1, std::fmin(q, m * .8 - q) / (SRm * .01)) : 0; b[i * 2 + (k >= m)] += (float)(a * std::sin(6.28318530718 * (k >= m ? 554.37 : 440) * k / SRm)); } tono = t; }
  if (cable == 2) { cableT = pu_hora(pu) - n / (double)SRm; for (int i = 0; i < n && i < 512; i++) { b[i * 2] += golpe[i]; b[i * 2 + 1] += golpe[i]; } cable = n >= 512 ? 4 : 3; }
}
static int cabK = 0; // cuánto del golpe ya salió, cuando el bloque es más corto que el golpe
static void medir(float *b, int n) { static double m = 0; LONGLONG a = ahora(); pu_audio(pu, b, n);
  if (cable == 3) { for (int i = 0; i < n && cabK < 512; i++, cabK++) { b[i * 2] += golpe[cabK]; b[i * 2 + 1] += golpe[cabK]; } if (cabK >= 512) cable = 4; }
  if (monit || tono || cable == 2) { cabK = n; sumar(b, n); }
  double u = (ahora() - a) * porTic() * SRm / n; m += (u - m) * .05; I[I_CARGA] = (uint32_t)(m * 1000); pu_tope(m, u); }

// una salida abierta, hasta que algo cambie. Devuelve falso si no se pudo abrir
static bool sonar(IMMDeviceEnumerator *e) {
  cambio = false; Cfg g; { std::lock_guard<std::mutex> l(mc); g = cfg; } P<IMMDevice> d; P<IAudioClient> c; P<IAudioClient3> c3; P<IAudioRenderClient> r; P<IAudioClock> ck; bool mio = equipo(e, g.id, eRender, &d); respaldo = !g.id.empty() && !mio;
  if (!mio) { g.par = g.excl = 0; if (FAILED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d))) return false; } if (FAILED(activar(d.p, &c))) return false;
  const uint32_t modo = I[I_MODO]; WAVEFORMATEX *w = nullptr; if (FAILED(c->GetMixFormat(&w))) return false; const int nc = w->nChannels; const DWORD ms = mascara(w); const bool dir_ = esFloat(w) && (int)w->nSamplesPerSec == SRm && nc >= 2; if (g.par * 2 + 1 >= nc) g.par = 0; int ch = 2, fo = 0; UINT32 paso = 0; bool ok = false; conExcl = false; // fo: 0 float, 1 entero 32, 2 entero 24, 3 entero 16
  if (g.excl && !exNo) { // solo Pulso usa el equipo: el retraso más corto que da Windows
    REFERENCE_TIME de = 100000, mi = 30000; c->GetDevicePeriod(&de, &mi); static const struct { int b, v; bool f; int k; } T[] = {{32, 32, true, 0}, {32, 32, false, 1}, {32, 24, false, 1}, {24, 24, false, 2}, {16, 16, false, 3}};
    for (int q = 0; q < 2 && !ok; q++) for (auto &t : T) { int z = q ? nc : 2; if (q ? nc == 2 : g.par > 0) break; WAVEFORMATEXTENSIBLE f = forma(z, SRm, t.b, t.v, t.f, z == nc ? ms : 0); if (c->IsFormatSupported(AUDCLNT_SHAREMODE_EXCLUSIVE, &f.Format, nullptr) != S_OK) continue;
      REFERENCE_TIME p = g.buf ? (REFERENCE_TIME)(g.buf * 1e7 / SRm + .5) : 50000; if (p < mi) p = mi; HRESULT h = c->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, p, p, &f.Format, nullptr);
      if (h == AUDCLNT_E_BUFFER_SIZE_NOT_ALIGNED) { UINT32 n = 0; c->GetBufferSize(&n); c.soltar(); if (FAILED(activar(d.p, &c))) { CoTaskMemFree(w); return false; } p = (REFERENCE_TIME)(n * 1e7 / SRm + .5); h = c->Initialize(AUDCLNT_SHAREMODE_EXCLUSIVE, AUDCLNT_STREAMFLAGS_EVENTCALLBACK, p, p, &f.Format, nullptr); }
      if (SUCCEEDED(h)) { ok = true; ch = z; fo = t.k; conExcl = true; snprintf(via, sizeof via, "exclusivo, %d bits", t.v); } else { c.soltar(); if (FAILED(activar(d.p, &c))) { CoTaskMemFree(w); return false; } } break; } }
  if (!ok && (g.buf ? g.buf <= SRm / 90 : !modo) && dir_ && SUCCEEDED(c->QueryInterface(__uuidof(IAudioClient3), (void **)&c3))) { // rápido: el paso más corto que permita el controlador
    UINT32 a, b, mi, ma; if (SUCCEEDED(c3->GetSharedModeEnginePeriod(w, &a, &b, &mi, &ma))) { UINT32 n = mi; if (g.buf) { n = (g.buf + b / 2) / b * b; n = n < mi ? mi : n > ma ? ma : n; } if (SUCCEEDED(c3->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, n, w, nullptr))) { ok = true; ch = nc; paso = n; snprintf(via, sizeof via, "rapido, paso %u", n); } } if (!ok) { c3.soltar(); c.soltar(); if (FAILED(activar(d.p, &c))) { CoTaskMemFree(w); return false; } } }
  CoTaskMemFree(w);
  if (!ok) { WAVEFORMATEXTENSIBLE f; if (g.par) f = forma(ch = nc, SRm, 32, 32, true, ms); else { f = {}; f.Format = {WAVE_FORMAT_IEEE_FLOAT, 2, (DWORD)SRm, (DWORD)SRm * 8, 8, 32, 0}; } REFERENCE_TIME t = g.buf ? (REFERENCE_TIME)(g.buf * 2e7 / SRm) : modo == 2 ? 1000000 : modo == 1 ? 400000 : 200000;
    HRESULT q = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, t, 0, &f.Format, nullptr); if (FAILED(q)) { snprintf(via, sizeof via, "error %08lx", (unsigned long)q); return false; } snprintf(via, sizeof via, "normal, %d ms", (int)(t / 10000)); }
  UINT32 N = 0; if (FAILED(c->SetEventHandle(ev)) || FAILED(c->GetBufferSize(&N)) || FAILED(c->GetService(__uuidof(IAudioRenderClient), (void **)&r))) return false; UINT64 fr = 0; if (FAILED(c->GetService(__uuidof(IAudioClock), (void **)&ck)) || FAILED(ck->GetFrequency(&fr))) fr = 0;
  const bool X = conExcl; REFERENCE_TIME L = 0; c->GetStreamLatency(&L); std::vector<float> b(N * 2); bool pri = true; UINT32 M = N; if (paso >= 256 && !X) M = paso + paso / 2 < N ? paso + paso / 2 : N; /* con pasos largos basta tener uno y medio listo: suena antes */ I[I_LAT] = (uint32_t)(M * 1e6 / SRm + L / 10); I[I_BLOQUE] = M; const int o0 = g.par * 2; double tot = 0; int nd = 0, sinR = 0; hayDesf = false;
  auto llenar = [&](UINT32 n) { BYTE *p; HRESULT h = r->GetBuffer(n, &p); if (FAILED(h)) return h; float *o = (float *)p; tot += n;
    if (!fo && ch == 2) medir(o, n); else { medir(b.data(), n); const int by = fo == 2 ? 3 : fo == 3 ? 2 : 4; memset(p, 0, (size_t)n * ch * by); for (UINT32 i = 0; i < n; i++) for (int k = 0; k < 2; k++) { float v = b[i * 2 + k]; if (!fo) { o[i * ch + o0 + k] = v; continue; } double s = v > 1 ? 1 : v < -1 ? -1 : v; BYTE *q = p + ((size_t)i * ch + o0 + k) * by; if (fo == 1) *(int32_t *)q = (int32_t)(s * 2147483392.); else if (fo == 2) { int32_t z = (int32_t)std::lrint(s * 8388607); q[0] = (BYTE)z; q[1] = (BYTE)(z >> 8); q[2] = (BYTE)(z >> 16); } else *(int16_t *)q = (int16_t)std::lrint(s * 32767); } }
    return r->ReleaseBuffer(n, 0); };
  auto reloj = [&] { UINT64 p = 0, q = 0; double z; if (fr && SUCCEEDED(ck->GetPosition(&p, &q)) && p) z = pu_hora(pu) - (tot / SRm - (double)p / fr) - q * 1e-7; else if (++sinR > 12) z = pu_hora(pu) - I[I_LAT] * 1e-6 - ahora() * porTic(); else return; /* hay controladores que no dicen por dónde van: se estima */ if (nd < 20) { nd++; desf = nd == 1 ? z : desf + (z - desf) / nd; } else desf = desf + (z - desf) * .02; if (nd > 4) hayDesf = true; };
  if (FAILED(llenar(M)) || FAILED(c->Start())) return false; I[I_ESTADO] = 1; avisar(1); LONGLONG u = ahora();
  while (!fin && !cambio && I[I_QUIERE] && I[I_MODO] == modo) {
    if (WaitForSingleObject(ev, 1000) != WAIT_OBJECT_0) { if (X && tot < SRm) exNo = true; break; } if (cambio) break;
    if (X) { LONGLONG a = ahora(); bool t = !pri && (a - u) * porTic() > 1.8 * N / SRm; u = a; if (FAILED(llenar(N))) break; if (t || (!pri && (ahora() - a) * porTic() * SRm > N)) I[I_CORTES]++; pri = false; }
    else { UINT32 q = 0; if (FAILED(c->GetCurrentPadding(&q))) break; const LONGLONG a = ahora(); if (M > q && FAILED(llenar(M - q))) break; /* hubo corte si ya no quedaba nada, o si calcular tardó más que lo que quedaba por sonar */ if (!pri && (!q || (ahora() - a) * porTic() * SRm > q)) I[I_CORTES]++; pri = false; }
    reloj();
  }
  c->Stop(); hayDesf = false; return true;
}
static DWORD WINAPI hiloAudio(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED); DWORD x = 0; HANDLE a = AvSetMmThreadCharacteristicsW(L"Pro Audio", &x); if (a) AvSetMmThreadPriority(a, AVRT_PRIORITY_CRITICAL); _mm_setcsr(_mm_getcsr() | 0x8040); // sin números diminutos que frenan al procesador
  { P<IMMDeviceEnumerator> e; enumerador(e); static Aviso av; if (e) e->RegisterEndpointNotificationCallback(&av); std::vector<float> b(SRm / 50 * 2); double k = porTic(); int fallas = 0;
    while (!fin) {
      if (!I[I_QUIERE]) { I[I_ESTADO] = 0; WaitForSingleObject(ev, 20); continue; } // en silencio no se trabaja
      if (e && sonar(e.p)) { fallas = 0; continue; }
      // sin salida de audio: el reloj avanza igual, y cada dos segundos se vuelve a intentar
      const bool pron = ++fallas < 6; I[I_ESTADO] = 2; I[I_LAT] = 0; avisar(1); double t0 = ahora() * k, hecho = 0; while (!fin && !cambio && I[I_QUIERE]) { double t = ahora() * k - t0; if (t > (pron ? .3 : 2) && e) break; while (hecho < t) { medir(b.data(), SRm / 100); hecho += .01; } WaitForSingleObject(ev, 5); }
    }
    if (e) e->UnregisterEndpointNotificationCallback(&av); }
  if (a) AvRevertMmThreadCharacteristics(a); CoUninitialize(); return 0;
}
// revisa la tubería cada milisegundo mientras hay actividad; en reposo, 60 veces por segundo
static DWORD WINAPI hiloOrdenes(LPVOID) { HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 2 /* alta resolución */, TIMER_ALL_ACCESS); int q = 0; while (!fin) { if (pu_bombear(pu)) q = 0; else q++; LARGE_INTEGER l; l.QuadPart = !I[I_QUIERE] ? -160000 : q < 3000 ? -10000 : -20000; if (t && SetWaitableTimer(t, &l, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(t, 100); else Sleep(I[I_QUIERE] ? 1 : 16); } if (t) CloseHandle(t); return 0; } // con el motor encendido, una tecla nunca espera más de 2 ms

// ---- entrada: micrófonos, guitarras. Solo existe mientras la ventana Audio está abierta o se graba
static std::atomic<long> malE{0}; static std::atomic<int> graba{0}; static std::deque<std::vector<float>> toma; static size_t tomaN = 0; static double tomaT = 0; // 1 pedida, 2 grabando, 3 parar
static std::mutex mr; static std::vector<wstring> resp; static void responder(const wstring &s) { { std::lock_guard<std::mutex> l(mr); resp.push_back(s); } avisar(2); }
static void guardar(int ch) { // una carpeta propia: la pantalla lee la toma desde ahí
  FILE *f = nullptr; _wfopen_s(&f, (dir + L"\\toma.f32").c_str(), L"wb"); bool ok = f != nullptr; if (f) { for (auto &v : toma) ok = ok && fwrite(v.data(), 4, v.size(), f) == v.size(); ok = !fclose(f) && ok; } wchar_t t[160]; swprintf(t, 160, L"a\ttoma\t%d\t%llu\t%.9f\t%d", ok ? ch : 0, (unsigned long long)tomaN, tomaT, SRm); toma.clear(); tomaN = 0; responder(t);
}
static void comparar(const std::vector<float> &m, int ch, double t0) { // busca el golpe dentro de lo grabado
  const int n = (int)(m.size() / ch); double e0 = 0, mej = 0; int en = 0; for (float x : golpe) e0 += x * x; int a = (int)((cableT - t0 - .05) * SRm), b = (int)((cableT - t0 + .7) * SRm); if (a < 0) a = 0; if (b > n - 512) b = n - 512;
  for (int c = 0; c < ch; c++) { double e = 1e-7; for (int i = 0; i < 512 && a + i < n; i++) e += m[(size_t)(a + i) * ch + c] * m[(size_t)(a + i) * ch + c]; for (int k = a; k < b; k++) { double s = 0; for (int i = 0; i < 512; i++) s += golpe[i] * m[(size_t)(k + i) * ch + c]; double q = std::fabs(s) / std::sqrt(e0 * (e > 1e-7 ? e : 1e-7)); if (q > mej) { mej = q; en = k; } double y = m[(size_t)(k + 512) * ch + c], z = m[(size_t)k * ch + c]; e += y * y - z * z; } }
  wchar_t t[120]; swprintf(t, 120, L"a\tcable\t%d\t%.3f\t%.2f", mej > .35 ? 1 : 0, (t0 + en / (double)SRm - cableT) * 1000, mej); responder(t);
}
static bool oir(IMMDeviceEnumerator *e) {
  cambioE = false; wstring id; { std::lock_guard<std::mutex> l(mc); id = entId; } if (id == L"-") return true; P<IMMDevice> d; P<IAudioClient> c; P<IAudioClient3> c3; P<IAudioCaptureClient> r; if (!equipo(e, id, eCapture, &d) && (!id.empty() || FAILED(e->GetDefaultAudioEndpoint(eCapture, eMultimedia, &d)))) { malE = 1; return false; } HRESULT hr = activar(d.p, &c); if (FAILED(hr)) { malE = hr; return false; }
  WAVEFORMATEX *w = nullptr; if (FAILED(hr = c->GetMixFormat(&w))) { malE = hr; return false; } const int ch = w->nChannels; bool ok = false; const DWORD ms = mascara(w); UINT32 pa = SRm / 100;
  if (esFloat(w) && (int)w->nSamplesPerSec == SRm && SUCCEEDED(c->QueryInterface(__uuidof(IAudioClient3), (void **)&c3))) { UINT32 a, b, mi, ma; if (SUCCEEDED(c3->GetSharedModeEnginePeriod(w, &a, &b, &mi, &ma)) && SUCCEEDED(c3->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, mi, w, nullptr))) { ok = true; pa = mi; } else { c3.soltar(); c.soltar(); if (FAILED(activar(d.p, &c))) { CoTaskMemFree(w); return false; } } }
  CoTaskMemFree(w); if (!ok) { WAVEFORMATEXTENSIBLE f = forma(ch, SRm, 32, 32, true, ms); if (FAILED(hr = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, 2000000, 0, &f.Format, nullptr))) { malE = hr; return false; } }
  if (FAILED(hr = c->SetEventHandle(evE)) || FAILED(hr = c->GetService(__uuidof(IAudioCaptureClient), (void **)&r)) || FAILED(hr = c->Start())) { malE = hr; return false; } malE = 0; I[I_ENTC] = ch; I[I_ENT] = 1; anP = pa; anR = anW.load(); avisar(3); std::vector<float> m, z; double tm = 0, sig = 0, ult = ahora() * porTic(); int mal = 0;
  while (!fin && !cambioE) {
    if (WaitForSingleObject(evE, 1000) != WAIT_OBJECT_0 && ++mal > 2) break; UINT32 n = 0; HRESULT h; int mo, a, b; { std::lock_guard<std::mutex> l(mc); mo = entMon; a = entA < ch ? entA : 0; b = entB < ch ? entB : a; } monit = mo != 0; if (ahora() * porTic() - ult > 3) break; // avisa pero no entrega nada: se abre otra vez
    while (SUCCEEDED(h = r->GetNextPacketSize(&n)) && n) {
      BYTE *p; DWORD fl = 0; UINT64 q = 0; if (FAILED(h = r->GetBuffer(&p, &n, &fl, nullptr, &q)) || h == AUDCLNT_S_BUFFER_EMPTY) break; mal = 0; ult = ahora() * porTic(); const float *x = (const float *)p; if (fl & AUDCLNT_BUFFERFLAGS_SILENT) { z.assign((size_t)n * ch, 0); x = z.data(); } const double t = (fl & AUDCLNT_BUFFERFLAGS_TIMESTAMP_ERROR) ? ahora() * porTic() - n / (double)SRm : q * 1e-7;
      for (int k = 0; k < ch && k < 16; k++) { float v = 0; for (UINT32 i = 0; i < n; i++) { float y = std::fabs(x[(size_t)i * ch + k]); if (y > v) v = y; } uint32_t u = I[I_NIV + k]; float o; memcpy(&o, &u, 4); if (v > o || !(o < 100)) { memcpy(&u, &v, 4); I[I_NIV + k] = u; } }
      if (mo) { uint32_t W = anW.load(std::memory_order_relaxed); for (UINT32 i = 0; i < n; i++, W++) { anillo[(W & 16383) * 2] = x[(size_t)i * ch + a]; anillo[(W & 16383) * 2 + 1] = x[(size_t)i * ch + b]; } anW.store(W, std::memory_order_release); }
      if (graba == 1 && hayDesf) { toma.clear(); tomaN = 0; tomaT = t + desf; sig = t; graba = 2; I[I_ENTG] = 1; }
      if (graba == 2 || graba == 3) { double falta = t - sig; if ((fl & AUDCLNT_BUFFERFLAGS_DATA_DISCONTINUITY) && tomaN && falta > .002 && falta < 5) { size_t k = (size_t)(falta * SRm + .5); toma.emplace_back(k * ch, 0.f); tomaN += k; sig += k / (double)SRm; I[I_ENTX]++; } if (toma.empty() || toma.back().size() + (size_t)n * ch > (size_t)SRm * ch) { toma.emplace_back(); toma.back().reserve((size_t)SRm * ch); } toma.back().insert(toma.back().end(), x, x + (size_t)n * ch); tomaN += n; sig += n / (double)SRm; }
      if (cable == 1 && hayDesf) { m.clear(); tm = t + desf; cable = 2; } if (cable >= 2) m.insert(m.end(), x, x + (size_t)n * ch);
      r->ReleaseBuffer(n);
    }
    if (FAILED(h)) break; if (cable == 4 && m.size() > (size_t)ch * SRm * 11 / 10) { comparar(m, ch, tm); m.clear(); cable = 0; }
    if (graba == 3) { graba = 0; I[I_ENTG] = 0; guardar(ch); }
  }
  c->Stop(); monit = false; if (graba) { graba = 0; I[I_ENTG] = 0; if (tomaN) guardar(ch); else responder(L"a\ttoma\t0\t0\t0\t0"); } if (cable) { cable = 0; responder(L"a\tcable\t0\t0\t0"); } I[I_ENT] = 0; return true;
}
static DWORD WINAPI hiloEntrada(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED); DWORD x = 0; HANDLE a = AvSetMmThreadCharacteristicsW(L"Pro Audio", &x);
  { P<IMMDeviceEnumerator> e; enumerador(e); while (!fin) { bool nada; { std::lock_guard<std::mutex> l(mc); nada = entId == L"-"; } if (nada) { I[I_ENT] = 0; if (graba) { graba = 0; responder(L"a\ttoma\t0\t0\t0\t0"); } WaitForSingleObject(evE, INFINITE); continue; } if (!e || !oir(e.p)) { I[I_ENT] = 2; if (graba) { graba = 0; responder(L"a\ttoma\t0\t0\t0\t0"); } avisar(3); WaitForSingleObject(evE, 2000); } } }
  if (a) AvRevertMmThreadCharacteristics(a); CoUninitialize(); return 0;
}

// ---- lo que pide y recibe la pantalla (hilo de la ventana)
static wstring texto(IPropertyStore *s, const PROPERTYKEY &k) { PROPVARIANT v; PropVariantInit(&v); wstring r; if (SUCCEEDED(s->GetValue(k, &v)) && v.vt == VT_LPWSTR && v.pwszVal) r = v.pwszVal; PropVariantClear(&v); for (auto &c : r) if (c < 32) c = 32; return r; }
static void lista() {
  P<IMMDeviceEnumerator> e; wstring t = L"a\tlista"; if (enumerador(e)) for (EDataFlow f : {eRender, eCapture}) {
    wstring df; { P<IMMDevice> d; LPWSTR i = nullptr; if (SUCCEEDED(e->GetDefaultAudioEndpoint(f, eMultimedia, &d)) && SUCCEEDED(d->GetId(&i))) df = i; CoTaskMemFree(i); }
    P<IMMDeviceCollection> l; UINT n = 0; if (FAILED(e->EnumAudioEndpoints(f, DEVICE_STATE_ACTIVE, &l)) || FAILED(l->GetCount(&n))) continue;
    for (UINT k = 0; k < n; k++) { P<IMMDevice> d; P<IPropertyStore> s; LPWSTR i = nullptr; if (FAILED(l->Item(k, &d)) || FAILED(d->GetId(&i))) continue; wstring id = i; CoTaskMemFree(i); if (FAILED(d->OpenPropertyStore(STGM_READ, &s))) continue; int ch = 2, sr = 0; PROPVARIANT v; PropVariantInit(&v); if (SUCCEEDED(s->GetValue(kForma, &v)) && v.vt == VT_BLOB && v.blob.cbSize >= 16) { auto w = (const WAVEFORMATEX *)v.blob.pBlobData; ch = w->nChannels; sr = w->nSamplesPerSec; } PropVariantClear(&v);
      t += wstring(L"\n") + (f == eRender ? L"S" : L"E") + L"\t" + id + L"\t" + texto(s.p, kDesc) + L"\t" + texto(s.p, kEquipo) + L"\t" + texto(s.p, kTipo) + L"\t" + std::to_wstring(ch) + L"\t" + std::to_wstring(sr) + L"\t" + (id == df ? L"1" : L"0"); } }
  pag(t);
}
static wstring cfgTxt() { std::lock_guard<std::mutex> l(mc); return cfg.id + L"\t" + std::to_wstring(cfg.par) + L"\t" + std::to_wstring(cfg.buf) + L"\t" + std::to_wstring(cfg.excl) + L"\t" + std::to_wstring(cfg.sr); }
static void estado() { wchar_t v[100]; swprintf(v, 100, L"%hs", via); pag(L"a\testado\t" + cfgTxt() + L"\t" + (respaldo ? L"1" : L"0") + L"\t" + (conExcl ? L"1" : L"0") + L"\t" + v); }
static std::vector<wstring> partes(const wstring &s) { std::vector<wstring> r; size_t a = 0, b; while ((b = s.find(L'\t', a)) != wstring::npos) { r.push_back(s.substr(a, b - a)); a = b + 1; } r.push_back(s.substr(a)); return r; }
static int num(const std::vector<wstring> &p, size_t i) { return i < p.size() ? _wtoi(p[i].c_str()) : 0; }
static void leer(const std::vector<wstring> &p, size_t i) { std::lock_guard<std::mutex> l(mc); cfg = {i < p.size() ? p[i] : L"", num(p, i + 1), num(p, i + 2), num(p, i + 3), num(p, i + 4)}; if (cfg.par < 0 || cfg.par > 15) cfg.par = 0; if (cfg.buf < 0 || cfg.buf > 4096) cfg.buf = 0; }
void audio_preparar(HWND v, const wstring &d, void (*p)(const wstring &)) { vent = v; dir = d; pag = p; wchar_t b[1024]; DWORD n = sizeof b; if (RegGetValueW(HKEY_CURRENT_USER, L"Software\\Pulso", L"audio", RRF_RT_REG_SZ, nullptr, b, &n) == ERROR_SUCCESS) leer(partes(b), 0); }
void audio_orden(const wstring &o) {
  auto p = partes(o); const wstring &k = p[0]; if (k == L"lista") { lista(); estado(); }
  else if (k == L"fijar") { leer(p, 1); wstring t = cfgTxt(); RegSetKeyValueW(HKEY_CURRENT_USER, L"Software\\Pulso", L"audio", REG_SZ, t.c_str(), (DWORD)((t.size() + 1) * 2)); exNo = false; cambio = true; if (ev) SetEvent(ev); }
  else if (!pu) return;
  else if (k == L"oir") { std::lock_guard<std::mutex> l(mc); wstring id = p.size() > 1 ? p[1] : L"-"; entMon = num(p, 2); entA = num(p, 3); entB = num(p, 4); if (id != entId) { entId = id; cambioE = true; if (!h3) h3 = CreateThread(nullptr, 1 << 20, hiloEntrada, nullptr, 0, nullptr); } SetEvent(evE); }
  else if (k == L"grabar") { graba = 1; SetEvent(evE); } else if (k == L"parar") { if (graba == 2) graba = 3; else { graba = 0; pag(L"a\ttoma\t0\t0\t0\t0"); } SetEvent(evE); }
  else if (k == L"permiso") ShellExecuteW(nullptr, L"open", L"ms-settings:privacy-microphone", nullptr, nullptr, SW_SHOWNORMAL);
  else if (k == L"tono") tono = SRm; else if (k == L"cable") { uint32_t s = 7; for (int i = 0; i < 512; i++) { s = s * 1664525 + 1013904223; golpe[i] = (float)((int32_t)s / 2147483648. * .5 * std::sin(3.14159265 * (i + .5) / 512)); } cable = 1; }
}
void audio_aviso(WPARAM k) {
  if (!pag) return; if (k == 0) SetTimer(vent, 10, 500, nullptr); // varios avisos seguidos cuentan como uno
  else if (k == 1) estado(); else if (k == 3) pag(L"a\tentrada\t" + std::to_wstring(I ? I[I_ENT].load() : 0) + L"\t" + std::to_wstring(I ? I[I_ENTC].load() : 0) + L"\t" + std::to_wstring((long)malE));
  else { std::vector<wstring> r; { std::lock_guard<std::mutex> l(mr); r.swap(resp); } for (auto &s : r) pag(s); }
}

void audio_abrir(uint8_t *mem, int sr) { SRm = sr; pu = pu_nuevo(mem, (float)sr, 1024); I = (A32 *)mem; ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); evE = CreateEventW(nullptr, FALSE, FALSE, nullptr); h1 = CreateThread(nullptr, 1 << 20, hiloAudio, nullptr, 0, nullptr); h2 = CreateThread(nullptr, 0, hiloOrdenes, nullptr, 0, nullptr); }
void audio_pagina() { if (!pu) return; { std::lock_guard<std::mutex> l(mc); entId = L"-"; entMon = 0; cambioE = true; } graba = 0; SetEvent(evE); pu_reinicio(pu); }
void audio_cerrar() { if (!pu) return; fin = true; SetEvent(ev); SetEvent(evE); HANDLE h[3] = {h1, h2, h3}; WaitForMultipleObjects(h3 ? 3 : 2, h, TRUE, 3000); }
std::string audio_informe() { if (!pu) return "sin motor nativo"; if (gra.empty()) { gra.resize(SRm * 2 * 4); pu_grabar(pu, gra.data(), gra.size(), &ngra); return ""; } double s = 0, m = 0; for (size_t i = 0; i < ngra; i++) { s += gra[i] * gra[i]; m = std::fmax(m, std::fabs(gra[i])); }
  char t[400]; snprintf(t, sizeof t, "motor nativo: estado %u, %u Hz, salida %s, espera %.1f ms, carga %.1f %%, cortes %u, nivel %.1f dB, pico %.2f, segundos medidos %.1f", I[I_ESTADO].load(), I[I_SR].load(), via, I[I_LAT] / 1000., I[I_CARGA] / 10., I[I_CORTES].load(), 10 * std::log10(s / (ngra + 1) + 1e-12), m, ngra / 2. / SRm); return t; }
