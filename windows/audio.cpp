// Salida de sonido de Pulso en Windows (WASAPI). Sigue al dispositivo predeterminado y se recupera solo si lo desconectan.
#include <windows.h>
#include <mmdeviceapi.h>
#include <audioclient.h>
#include <avrt.h>
#include <xmmintrin.h>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <vector>
#include "audio.h"
#include "puente.h"
#ifndef AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM
#define AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM 0x80000000
#define AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY 0x08000000
#endif
typedef std::atomic<uint32_t> A32;
template <class T> struct P { T *p = nullptr; ~P() { if (p) p->Release(); } T *operator->() { return p; } T **operator&() { return &p; } explicit operator bool() { return p; } };
static const GUID kEnum = {0xBCDE0395, 0xE52F, 0x467C, {0x8E, 0x3D, 0xC4, 0x57, 0x92, 0x91, 0x69, 0x2E}}, kFloat = {3, 0, 0x10, {0x80, 0, 0, 0xaa, 0, 0x38, 0x9b, 0x71}};
static Puente *pu; static A32 *I; static std::atomic<bool> fin{false}, cambio{false}; static HANDLE ev, h1, h2; static int SRm = 48000; static std::vector<float> gra; static size_t ngra = 0; static char via[96] = "sin abrir";

struct Aviso : IMMNotificationClient { // el usuario cambió de audífonos o parlantes
  ULONG STDMETHODCALLTYPE AddRef() override { return 1; } ULONG STDMETHODCALLTYPE Release() override { return 1; }
  HRESULT STDMETHODCALLTYPE QueryInterface(REFIID i, void **o) override { if (i == __uuidof(IUnknown) || i == __uuidof(IMMNotificationClient)) { *o = this; return S_OK; } *o = nullptr; return E_NOINTERFACE; }
  HRESULT STDMETHODCALLTYPE OnDefaultDeviceChanged(EDataFlow f, ERole r, LPCWSTR) override { if (f == eRender && r == eMultimedia) { cambio = true; SetEvent(ev); } return S_OK; }
  HRESULT STDMETHODCALLTYPE OnDeviceAdded(LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceRemoved(LPCWSTR) override { return S_OK; } HRESULT STDMETHODCALLTYPE OnDeviceStateChanged(LPCWSTR, DWORD) override { return S_OK; } HRESULT STDMETHODCALLTYPE OnPropertyValueChanged(LPCWSTR, const PROPERTYKEY) override { return S_OK; }
};
static bool esFloat(const WAVEFORMATEX *w) { return w->wBitsPerSample == 32 && (w->wFormatTag == WAVE_FORMAT_IEEE_FLOAT || (w->wFormatTag == WAVE_FORMAT_EXTENSIBLE && ((const WAVEFORMATEXTENSIBLE *)w)->SubFormat == kFloat)); }

int audio_frecuencia() {
  P<IMMDeviceEnumerator> e; P<IMMDevice> d; P<IAudioClient> c; WAVEFORMATEX *w = nullptr; int r = 48000;
  if (SUCCEEDED(CoCreateInstance(kEnum, nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&e)) && SUCCEEDED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)) && SUCCEEDED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)&c)) && SUCCEEDED(c->GetMixFormat(&w))) r = w->nSamplesPerSec;
  if (w) CoTaskMemFree(w); return r < 44100 ? 44100 : r > 96000 ? 48000 : r; // salidas a 192 kHz: Windows convierte, no se gasta de más
}

static LONGLONG ahora() { LARGE_INTEGER q; QueryPerformanceCounter(&q); return q.QuadPart; } static double porTic() { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1.0 / f.QuadPart; }
static void medir(float *b, int n) { static double k = porTic(), m = 0; LONGLONG a = ahora(); pu_audio(pu, b, n); double u = (ahora() - a) * k * SRm / n; m += (u - m) * .05; I[I_CARGA] = (uint32_t)(m * 1000); }

// una salida abierta, hasta que algo cambie. Devuelve falso si no se pudo abrir
static bool sonar(IMMDeviceEnumerator *e) {
  P<IMMDevice> d; P<IAudioClient> c; P<IAudioClient3> c3; P<IAudioRenderClient> r; if (FAILED(e->GetDefaultAudioEndpoint(eRender, eMultimedia, &d)) || FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)&c))) return false;
  const uint32_t modo = I[I_MODO]; WAVEFORMATEX *w = nullptr; if (FAILED(c->GetMixFormat(&w))) return false; int ch = 2; bool ok = false;
  if (!modo && esFloat(w) && (int)w->nSamplesPerSec == SRm && w->nChannels >= 2 && SUCCEEDED(c->QueryInterface(__uuidof(IAudioClient3), (void **)&c3))) { // rápido: el paso más corto que permita el controlador
    UINT32 a, b, mi, ma; if (SUCCEEDED(c3->GetSharedModeEnginePeriod(w, &a, &b, &mi, &ma)) && SUCCEEDED(c3->InitializeSharedAudioStream(AUDCLNT_STREAMFLAGS_EVENTCALLBACK, mi, w, nullptr))) { ok = true; ch = w->nChannels; snprintf(via, sizeof via, "rapido, paso %u", mi); } }
  CoTaskMemFree(w); if (!modo && !ok) { c.p->Release(); c.p = nullptr; if (FAILED(d->Activate(__uuidof(IAudioClient), CLSCTX_ALL, nullptr, (void **)&c))) return false; }
  if (!ok) { WAVEFORMATEX f = {WAVE_FORMAT_IEEE_FLOAT, 2, (DWORD)SRm, (DWORD)SRm * 8, 8, 32, 0}; REFERENCE_TIME t = modo == 2 ? 1000000 : modo == 1 ? 400000 : 200000;
    HRESULT q = c->Initialize(AUDCLNT_SHAREMODE_SHARED, AUDCLNT_STREAMFLAGS_EVENTCALLBACK | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM | AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY, t, 0, &f, nullptr); if (FAILED(q)) { snprintf(via, sizeof via, "error %08lx", (unsigned long)q); return false; } snprintf(via, sizeof via, "normal, %d ms", (int)(t / 10000)); }
  UINT32 N = 0; if (FAILED(c->SetEventHandle(ev)) || FAILED(c->GetBufferSize(&N)) || FAILED(c->GetService(__uuidof(IAudioRenderClient), (void **)&r))) return false;
  REFERENCE_TIME L = 0; c->GetStreamLatency(&L); I[I_LAT] = (uint32_t)(N * 1e6 / SRm + L / 10); I[I_BLOQUE] = N; std::vector<float> b(N * 2); bool pri = true; cambio = false;
  auto llenar = [&](UINT32 n) { BYTE *p; HRESULT h = r->GetBuffer(n, &p); if (FAILED(h)) return h; float *o = (float *)p; if (ch == 2) medir(o, n); else { medir(b.data(), n); for (UINT32 i = 0; i < n; i++) { o[i * ch] = b[i * 2]; o[i * ch + 1] = b[i * 2 + 1]; for (int k = 2; k < ch; k++) o[i * ch + k] = 0; } } return r->ReleaseBuffer(n, 0); };
  if (FAILED(llenar(N)) || FAILED(c->Start())) return false; I[I_ESTADO] = 1;
  while (!fin && !cambio && I[I_QUIERE] && I[I_MODO] == modo) {
    if (WaitForSingleObject(ev, 1000) != WAIT_OBJECT_0) break; UINT32 q = 0; if (FAILED(c->GetCurrentPadding(&q))) break; if (!q && !pri) I[I_CORTES]++; pri = false; if (N > q && FAILED(llenar(N - q))) break;
  }
  c->Stop(); return true;
}
static DWORD WINAPI hiloAudio(LPVOID) {
  CoInitializeEx(nullptr, COINIT_MULTITHREADED); DWORD x = 0; HANDLE a = AvSetMmThreadCharacteristicsW(L"Pro Audio", &x); _mm_setcsr(_mm_getcsr() | 0x8040); // sin números diminutos que frenan al procesador
  { P<IMMDeviceEnumerator> e; CoCreateInstance(kEnum, nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator), (void **)&e); static Aviso av; if (e) e->RegisterEndpointNotificationCallback(&av); std::vector<float> b(SRm / 50 * 2); double k = porTic();
    while (!fin) {
      if (!I[I_QUIERE]) { I[I_ESTADO] = 0; WaitForSingleObject(ev, 20); continue; } // en silencio no se trabaja
      if (e && sonar(e.p)) continue;
      // sin salida de audio: el reloj avanza igual, y cada dos segundos se vuelve a intentar
      I[I_ESTADO] = 2; I[I_LAT] = 0; cambio = false; double t0 = ahora() * k, hecho = 0; while (!fin && !cambio && I[I_QUIERE]) { double t = ahora() * k - t0; if (t > 2 && e) break; while (hecho < t) { medir(b.data(), SRm / 100); hecho += .01; } WaitForSingleObject(ev, 5); }
    }
    if (e) e->UnregisterEndpointNotificationCallback(&av); }
  if (a) AvRevertMmThreadCharacteristics(a); CoUninitialize(); return 0;
}
// revisa la tubería cada milisegundo mientras hay actividad; en reposo, 60 veces por segundo
static DWORD WINAPI hiloOrdenes(LPVOID) { HANDLE t = CreateWaitableTimerExW(nullptr, nullptr, 2 /* alta resolución */, TIMER_ALL_ACCESS); int q = 0; while (!fin) { if (pu_bombear(pu)) q = 0; else q++; LARGE_INTEGER l; l.QuadPart = I[I_QUIERE] && q < 3000 ? -10000 : -160000; if (t && SetWaitableTimer(t, &l, 0, nullptr, nullptr, FALSE)) WaitForSingleObject(t, 100); else Sleep(l.QuadPart == -10000 ? 1 : 16); } if (t) CloseHandle(t); return 0; }

void audio_abrir(uint8_t *mem, int sr) { SRm = sr; pu = pu_nuevo(mem, (float)sr, 256); I = (A32 *)mem; ev = CreateEventW(nullptr, FALSE, FALSE, nullptr); h1 = CreateThread(nullptr, 1 << 20, hiloAudio, nullptr, 0, nullptr); h2 = CreateThread(nullptr, 0, hiloOrdenes, nullptr, 0, nullptr); }
void audio_pagina() { if (pu) pu_reinicio(pu); }
void audio_cerrar() { if (!pu) return; fin = true; SetEvent(ev); HANDLE h[2] = {h1, h2}; WaitForMultipleObjects(2, h, TRUE, 3000); }
std::string audio_informe() { if (!pu) return "sin motor nativo"; if (gra.empty()) { gra.resize(SRm * 2 * 4); pu_grabar(pu, gra.data(), gra.size(), &ngra); return ""; } double s = 0, m = 0; for (size_t i = 0; i < ngra; i++) { s += gra[i] * gra[i]; m = std::fmax(m, std::fabs(gra[i])); }
  char t[400]; snprintf(t, sizeof t, "motor nativo: estado %u, %u Hz, salida %s, espera %.1f ms, carga %.1f %%, cortes %u, nivel %.1f dB, pico %.2f, segundos medidos %.1f", I[I_ESTADO].load(), I[I_SR].load(), via, I[I_LAT] / 1000., I[I_CARGA] / 10., I[I_CORTES].load(), 10 * std::log10(s / (ngra + 1) + 1e-12), m, ngra / 2. / SRm); return t; }
