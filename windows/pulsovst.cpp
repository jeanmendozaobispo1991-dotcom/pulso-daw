// Proceso aparte donde viven los plugins VST3. Si uno falla, Pulso sigue sonando.
//   PulsoVST --revisar archivo salida      mira qué plugins trae un archivo
//   PulsoVST --abrir archivo ventana pid   los abre y obedece a Pulso
#define NOMINMAX
#include <windows.h>
#include <avrt.h>
#include <dwmapi.h>
#include <ole2.h>
#include <shellapi.h>
#include <xmmintrin.h>
#include <cstdio>
#include <map>
#include <memory>
#include <string>
#include <vector>
#include "vstcaja.h"
#include "public.sdk/source/vst/hosting/module.h"
#include "public.sdk/source/vst/hosting/hostclasses.h"
#include "public.sdk/source/vst/hosting/plugprovider.h"
#include "public.sdk/source/vst/hosting/processdata.h"
#include "public.sdk/source/vst/hosting/eventlist.h"
#include "public.sdk/source/vst/hosting/parameterchanges.h"
#include "public.sdk/source/common/memorystream.h"
#include "public.sdk/source/vst/utility/stringconvert.h"
#include "pluginterfaces/gui/iplugview.h"
#include "pluginterfaces/gui/iplugviewcontentscalesupport.h"
#include "pluginterfaces/vst/ivstaudioprocessor.h"
#include "pluginterfaces/vst/ivsteditcontroller.h"
#include "pluginterfaces/vst/ivstevents.h"
#include "pluginterfaces/vst/ivstmidicontrollers.h"
#include "pluginterfaces/vst/ivstnoteexpression.h"
#include "pluginterfaces/vst/ivstprocesscontext.h"
using namespace Steinberg; using namespace Steinberg::Vst; using std::wstring; using std::string;
namespace Steinberg { DEF_CLASS_IID(IPlugFrame) DEF_CLASS_IID(IPlugViewContentScaleSupport) }
enum { WM_VST = WM_APP + 7 };
static HWND yo, pulso, duena; /* dueña invisible: así las ventanas no llenan la barra de tareas */ static wstring ruta; static VST3::Hosting::Module::Ptr modulo; static HINSTANCE hi;

static wstring W16(const string &s) { int k = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); wstring w(k, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], k); return w; }
static string U8(const wstring &w) { int k = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); string s(k, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], k, nullptr, nullptr); return s; }
static string limpio(string s) { for (char &c : s) if (c == '\t' || c == '\n' || c == '\r') c = ' '; return s; } static wstring limpio(wstring s) { for (wchar_t &c : s) if (c < 32) c = ' '; return s; }
static void decir(const wstring &s) { COPYDATASTRUCT c{3, (DWORD)((s.size() + 1) * 2), (void *)s.c_str()}; SendMessageTimeoutW(pulso, WM_COPYDATA, (WPARAM)yo, (LPARAM)&c, SMTO_ABORTIFHUNG, 4000, nullptr); }
static const char *A64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
static wstring b64(const std::vector<uint8_t> &v) { wstring o; o.reserve(v.size() * 4 / 3 + 4); for (size_t i = 0; i < v.size(); i += 3) { uint32_t x = v[i] << 16 | (i + 1 < v.size() ? v[i + 1] << 8 : 0) | (i + 2 < v.size() ? v[i + 2] : 0); o += A64[x >> 18]; o += A64[x >> 12 & 63]; o += i + 1 < v.size() ? A64[x >> 6 & 63] : '='; o += i + 2 < v.size() ? A64[x & 63] : '='; } return o; }
static std::vector<uint8_t> d64(const wstring &s) { static int T[128]; static bool l = false; if (!l) { for (int &t : T) t = -1; for (int i = 0; i < 64; i++) T[(int)A64[i]] = i; l = true; } std::vector<uint8_t> o; uint32_t x = 0; int n = 0; for (wchar_t c : s) { if (c > 127 || T[c] < 0) continue; x = x << 6 | T[c]; n += 6; if (n >= 8) { n -= 8; o.push_back(x >> n & 255); } } return o; }

// cola de un solo escritor y un solo lector, para pasar controles entre hilos sin esperas
struct Cola { struct E { ParamID id; double v; }; E e[2048]; std::atomic<uint32_t> w{0}, r{0}; void pon(ParamID i, double v) { uint32_t a = w.load(std::memory_order_relaxed); if (a - r.load(std::memory_order_acquire) >= 2048) return; e[a & 2047] = {i, v}; w.store(a + 1, std::memory_order_release); } bool saca(E &x) { uint32_t a = r.load(std::memory_order_relaxed); if (a == w.load(std::memory_order_acquire)) return false; x = e[a & 2047]; r.store(a + 1, std::memory_order_release); return true; } };

template <class T> static IPtr<T> como(FUnknown *u) { T *t = nullptr; if (u && u->queryInterface(T::iid, (void **)&t) == kResultOk && t) return owned(t); return nullptr; }
struct Plug : IComponentHandler, IPlugFrame {
  int n = 0; Caja *c = nullptr; HANDLE map = nullptr, ida = nullptr, vuelta = nullptr, hilo = nullptr; std::atomic<bool> fin{false}, repara{false}; string nombre;
  IPtr<PlugProvider> pr; IPtr<IComponent> co; IPtr<IEditController> ed; IPtr<IAudioProcessor> ap; IPtr<IPlugView> vista; HWND w = nullptr; bool ajusta = false, instr = false, nexp = false; int32 ni = 0, no = 0; Cola aDSP, aUI; ULONGLONG ult = 0; ParamID ultId = 0; ParamID pbend = kNoParamId;
  tresult PLUGIN_API queryInterface(const TUID i, void **o) override { if (FUnknownPrivate::iidEqual(i, IComponentHandler::iid) || FUnknownPrivate::iidEqual(i, FUnknown::iid)) { *o = static_cast<IComponentHandler *>(this); return kResultOk; } if (FUnknownPrivate::iidEqual(i, IPlugFrame::iid)) { *o = static_cast<IPlugFrame *>(this); return kResultOk; } *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1000; } uint32 PLUGIN_API release() override { return 1000; }
  wstring id() const { return std::to_wstring(n); }
  // el usuario mueve una perilla en la ventana del plugin
  tresult PLUGIN_API beginEdit(ParamID i) override { avisar(i, L"toma", ed ? ed->getParamNormalized(i) : 0); return kResultOk; }
  tresult PLUGIN_API performEdit(ParamID i, ParamValue v) override { aDSP.pon(i, v); ULONGLONG t = GetTickCount64(); if (t - ult > 25 || i != ultId) { ult = t; ultId = i; avisar(i, L"mueve", v); } return kResultOk; }
  tresult PLUGIN_API endEdit(ParamID i) override { avisar(i, L"suelta", ed ? ed->getParamNormalized(i) : 0); return kResultOk; }
  tresult PLUGIN_API restartComponent(int32 f) override { if (f & (kLatencyChanged | kIoChanged | kReloadComponent)) { repara = true; PostMessageW(yo, WM_VST, 5, n); } if (f & kParamValuesChanged) decir(L"cambio\t" + id()); return kResultOk; }
  std::map<ParamID, wstring> noms; void avisar(ParamID i, const wchar_t *q, double v) { wstring t; if (ed) { if (noms.empty()) for (int32 k = 0, m = ed->getParameterCount(); k < m; k++) { ParameterInfo p{}; if (ed->getParameterInfo(k, p) == kResultOk) noms[p.id] = limpio(wstring((wchar_t *)p.title)); } auto z = noms.find(i); if (z != noms.end()) t = z->second; } decir(L"perilla\t" + id() + L"\t" + q + L"\t" + std::to_wstring(i) + L"\t" + std::to_wstring(v) + L"\t" + t); }

  bool abrir(const wstring &uid, const wstring &N, const wstring &est, wstring &err) {
    map = OpenFileMappingW(FILE_MAP_ALL_ACCESS, FALSE, N.c_str()); if (map) c = (Caja *)MapViewOfFile(map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Caja)); ida = OpenEventW(SYNCHRONIZE | EVENT_MODIFY_STATE, FALSE, (N + L".i").c_str()); vuelta = OpenEventW(EVENT_MODIFY_STATE | SYNCHRONIZE, FALSE, (N + L".v").c_str()); if (!c || !ida || !vuelta) { err = L"No hay memoria compartida"; return false; }
    auto &f = modulo->getFactory(); string u = U8(uid); for (auto &k : f.classInfos()) if (k.category() == kVstAudioEffectClass && (k.ID().toString() == u)) { nombre = k.name(); instr = k.subCategoriesString().find("Instrument") != string::npos; pr = owned(new PlugProvider(f, k, true)); break; }
    if (!pr) { err = L"El archivo ya no trae este plugin"; return false; } if (!pr->initialize() && !pr->getComponentPtr()) { err = L"El plugin no quiso iniciar"; return false; }
    co = pr->getComponentPtr(); ed = pr->getControllerPtr(); if (co) ap = como<IAudioProcessor>(co); if (!co || !ap) { err = L"No procesa audio"; return false; } if (ed) ed->setComponentHandler(this);
    if (est.size()) poner(d64(est)); else if (ed) { MemoryStream s; if (co->getState(&s) == kResultOk) { s.seek(0, IBStream::kIBSeekSet, nullptr); ed->setComponentState(&s); } } if (!preparar(err)) return false; buscarSlide();
    hilo = CreateThread(nullptr, 1 << 20, [](LPVOID p) -> DWORD { ((Plug *)p)->audio(); return 0; }, this, 0, nullptr); c->listo = 1; return true;
  }
  void buscarSlide() { if (!ed) return; if (auto x = como<INoteExpressionController>(ed)) { NoteExpressionTypeInfo t{}; for (int32 i = 0, m = x->getNoteExpressionCount(0, 0); i < m; i++) if (x->getNoteExpressionInfo(0, 0, i, t) == kResultOk && t.typeId == kTuningTypeID) nexp = true; } if (auto x = como<IMidiMapping>(ed)) if (x->getMidiControllerAssignment(0, 0, kPitchBend, pbend) != kResultOk) pbend = kNoParamId; }
  HostProcessData d; EventList el{VE}; ParameterChanges pi, po; ProcessContext px{}; std::vector<float> mudo;
  bool preparar(wstring &err) {
    ni = co->getBusCount(kAudio, kInput); no = co->getBusCount(kAudio, kOutput); std::vector<SpeakerArrangement> I(ni, SpeakerArr::kEmpty), O(no, SpeakerArr::kEmpty); for (int32 i = 0; i < ni; i++) ap->getBusArrangement(kInput, i, I[i]); for (int32 i = 0; i < no; i++) ap->getBusArrangement(kOutput, i, O[i]); auto I0 = I, O0 = O; if (ni) I[0] = SpeakerArr::kStereo; if (no) O[0] = SpeakerArr::kStereo; ap->setBusArrangements(ni ? I.data() : nullptr, ni, no ? O.data() : nullptr, no); // si no acepta estéreo, se usa lo que traiga
    ProcessSetup s{c->fuera ? kOffline : kRealtime, kSample32, VB, c->sr}; if (ap->canProcessSampleSize(kSample32) != kResultTrue || ap->setupProcessing(s) != kResultOk) { err = L"No acepta esta frecuencia"; return false; }
    if (!no) { err = L"No tiene salida de audio"; return false; } for (int32 i = 0; i < ni; i++) co->activateBus(kAudio, kInput, i, i == 0); for (int32 i = 0; i < no; i++) co->activateBus(kAudio, kOutput, i, i == 0); for (int32 i = 0, m = co->getBusCount(kEvent, kInput); i < m; i++) co->activateBus(kEvent, kInput, i, true);
    if (co->setActive(true) != kResultOk) { err = L"No se pudo activar"; return false; } if (!d.prepare(*co, VB, kSample32)) { err = L"No hay memoria para el audio"; return false; } d.processMode = s.processMode; d.inputEvents = &el; d.inputParameterChanges = &pi; d.outputParameterChanges = &po; d.outputEvents = nullptr; d.processContext = &px; pi.setMaxParameters(1024); po.setMaxParameters(1024); ap->setProcessing(true); c->latencia = ap->getLatencySamples(); return true;
  }
  void parar() { if (ap) ap->setProcessing(false); if (co) co->setActive(false); d.unprepare(); }
  // ---- hilo de audio de este plugin ----
  void audio() {
    DWORD x = 0; HANDLE a = AvSetMmThreadCharacteristicsW(L"Pro Audio", &x); _mm_setcsr(_mm_getcsr() | 0x8040); LARGE_INTEGER f, t0, t1; QueryPerformanceFrequency(&f); double med = 0;
    while (!fin) {
      if (WaitForSingleObject(ida, 500) != WAIT_OBJECT_0) continue; if (fin) break; QueryPerformanceCounter(&t0); bloque(); QueryPerformanceCounter(&t1); med += ((t1.QuadPart - t0.QuadPart) * 1. / f.QuadPart * c->sr / VB - med) * .03; c->carga = (uint32_t)(med * 1000); c->hecho.store(c->pedido); SetEvent(vuelta); }
    if (a) AvRevertMmThreadCharacteristics(a);
  }
  CRITICAL_SECTION cs; Plug() { InitializeCriticalSection(&cs); } virtual ~Plug() { DeleteCriticalSection(&cs); }
  void bloque() {
    if (!TryEnterCriticalSection(&cs)) { memset(c->out, 0, sizeof c->out); if (ni) memcpy(c->out, c->in, sizeof c->out); return; } // se está reiniciando: pasa el sonido tal cual
    el.clear(); pi.clearQueue(); po.clearQueue(); auto par = [&](ParamID i, int o, double v) { int32 k; if (auto q = pi.addParameterData(i, k)) q->addPoint(o, v < 0 ? 0 : v > 1 ? 1 : v, k); };
    Cola::E u; while (aDSP.saca(u)) par(u.id, 0, u.v);
    for (int i = 0; i < c->nEv && i < VE; i++) { VEv &v = c->ev[i]; Event e{}; e.sampleOffset = v.off; e.ppqPosition = c->ppq; e.flags = Event::kIsLive;
      if (v.k == V_ON) { e.type = Event::kNoteOnEvent; e.noteOn = {0, (int16)v.n, 0, (float)(v.v > 1 ? 1 : v.v), 0, v.id}; el.addEvent(e); if (!nexp && pbend != kNoParamId && bend != .5) par(pbend, v.off, bend = .5); }
      else if (v.k == V_OFF) { e.type = Event::kNoteOffEvent; e.noteOff = {0, (int16)v.n, 0, v.id, 0}; el.addEvent(e); }
      else if (v.k == V_TONO) { if (nexp) { e.type = Event::kNoteExpressionValueEvent; e.noteExpressionValue = {kTuningTypeID, v.id, v.v / 240 + .5}; el.addEvent(e); } else if (pbend != kNoParamId) par(pbend, v.off, bend = v.v / 4 + .5); }
      else if (v.k == V_PAR) { par((ParamID)v.id, v.off, v.v); aUI.pon((ParamID)v.id, v.v); } }
    px.state = ProcessContext::kTempoValid | ProcessContext::kTimeSigValid | ProcessContext::kProjectTimeMusicValid | ProcessContext::kContTimeValid | ProcessContext::kBarPositionValid | (c->tocando ? ProcessContext::kPlaying : 0); px.sampleRate = c->sr; px.tempo = c->tempo; px.projectTimeMusic = c->ppq; px.barPositionMusic = (double)(int64)(c->ppq / 4) * 4; px.projectTimeSamples = c->tocando ? (TSamples)(c->ppq * 60 / c->tempo * c->sr) : c->muestra; px.continousTimeSamples = c->muestra; px.timeSigNumerator = px.timeSigDenominator = 4;
    d.numSamples = VB; if (ni && d.inputs[0].channelBuffers32) { auto &b = d.inputs[0]; b.silenceFlags = 0; if (b.numChannels == 1) for (int j = 0; j < VB; j++) b.channelBuffers32[0][j] = (c->in[0][j] + c->in[1][j]) * .5f; else for (int h = 0; h < 2; h++) memcpy(b.channelBuffers32[h], c->in[h], VB * 4); }
    for (int32 k = 0; k < d.numOutputs; k++) d.outputs[k].silenceFlags = 0; bool ok = ap->process(d) == kResultOk; auto &o = d.outputs[0];
    if (!ok || o.numChannels < 1) memset(c->out, 0, sizeof c->out); else for (int h = 0; h < 2; h++) { float *s = o.channelBuffers32[o.numChannels > 1 ? h : 0]; for (int j = 0; j < VB; j++) { float x = s[j]; c->out[h][j] = x > -64 && x < 64 ? x : 0; } }
    for (int32 k = 0, m = po.getParameterCount(); k < m; k++) if (auto q = po.getParameterData(k)) { int32 o2; ParamValue v; if (q->getPointCount() > 0 && q->getPoint(q->getPointCount() - 1, o2, v) == kResultOk) aUI.pon(q->getParameterId(), v); }
    LeaveCriticalSection(&cs);
  }
  double bend = .5;
  void reiniciar() { EnterCriticalSection(&cs); parar(); wstring e; preparar(e); LeaveCriticalSection(&cs); repara = false; decir(L"espera\t" + id() + L"\t" + std::to_wstring(c->latencia.load())); }
  // ---- estado: se guarda dentro del proyecto ----
  std::vector<uint8_t> sacar() { std::vector<uint8_t> o; auto add = [&](MemoryStream &m) { uint32_t k = (uint32_t)m.getSize(); o.insert(o.end(), (uint8_t *)&k, (uint8_t *)&k + 4); o.insert(o.end(), (uint8_t *)m.getData(), (uint8_t *)m.getData() + k); }; MemoryStream a, b; co->getState(&a); if (ed) ed->getState(&b); add(a); add(b); return o; }
  void poner(std::vector<uint8_t> v) { uint32_t a = 0, b = 0; if (v.size() < 4) return; memcpy(&a, v.data(), 4); if (v.size() - 4 < a) return; MemoryStream s(v.data() + 4, a); co->setState(&s); if (ed) { s.seek(0, IBStream::kIBSeekSet, nullptr); ed->setComponentState(&s); } size_t i = 4 + (size_t)a; if (v.size() >= i + 4) { memcpy(&b, &v[i], 4); if (b && v.size() - i - 4 >= b && ed) { MemoryStream q(&v[i + 4], b); ed->setState(&q); } } }
  // ---- ventana ----
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Plug *p = (Plug *)GetWindowLongPtrW(h, GWLP_USERDATA); if (p) switch (m) {
      case WM_SIZE: if (p->vista && !p->ajusta && w != SIZE_MINIMIZED && p->vista->canResize() == kResultTrue) { ViewRect r(0, 0, LOWORD(l), HIWORD(l)); p->vista->onSize(&r); } return 0;
      case WM_SIZING: if (p->vista && p->vista->canResize() == kResultTrue) { RECT *r = (RECT *)l, a{}; AdjustWindowRectExForDpi(&a, GetWindowLongW(h, GWL_STYLE), FALSE, 0, GetDpiForWindow(h)); int dx = a.right - a.left, dy = a.bottom - a.top; ViewRect v(0, 0, r->right - r->left - dx, r->bottom - r->top - dy); if (p->vista->checkSizeConstraint(&v) == kResultTrue) { if (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) r->left = r->right - v.getWidth() - dx; else r->right = r->left + v.getWidth() + dx; if (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - v.getHeight() - dy; else r->bottom = r->top + v.getHeight() + dy; } return TRUE; } break;
      case WM_TIMER: { Cola::E e; int k = 0; while (k++ < 512 && p->aUI.saca(e)) if (p->ed) p->ed->setParamNormalized(e.id, e.v); return 0; }
      case WM_CLOSE: p->ventana(false); return 0; case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); FillRect((HDC)w, &r, (HBRUSH)GetStockObject(BLACK_BRUSH)); return 1; }
      case WM_ACTIVATEAPP: PostMessageW(pulso, WM_VST, 3, w); break; }
    return DefWindowProcW(h, m, w, l);
  }
  tresult PLUGIN_API resizeView(IPlugView *v, ViewRect *r) override { if (!w || !r) return kInvalidArgument; ajusta = true; RECT a{0, 0, r->getWidth(), r->getHeight()}; AdjustWindowRectExForDpi(&a, GetWindowLongW(w, GWL_STYLE), FALSE, 0, GetDpiForWindow(w)); SetWindowPos(w, nullptr, 0, 0, a.right - a.left, a.bottom - a.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); ajusta = false; v->onSize(r); return kResultTrue; }
  void ventana(bool abre, const wstring &tit = L"") {
    if (!abre) { if (w) { RECT r; GetWindowRect(w, &r); px_ = r.left; py_ = r.top; } if (vista) { vista->setFrame(nullptr); vista->removed(); vista = nullptr; } if (w) { DestroyWindow(w); w = nullptr; decir(L"ventana\t" + id() + L"\t0"); } return; }
    if (w) { ShowWindow(w, SW_SHOWNORMAL); SetForegroundWindow(w); return; } if (!ed) { decir(L"error\t" + id() + L"\tEste plugin no tiene ventana propia"); return; } vista = owned(ed->createView(ViewType::kEditor)); if (!vista || vista->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) { vista = nullptr; decir(L"error\t" + id() + L"\tEste plugin no tiene ventana propia"); return; }
    bool can = vista->canResize() == kResultTrue; DWORD es = WS_CAPTION | WS_SYSMENU | WS_CLIPCHILDREN | (can ? WS_THICKFRAME | WS_MAXIMIZEBOX : 0); RECT q; GetWindowRect(pulso, &q); w = CreateWindowExW(WS_EX_TOPMOST, L"PulsoPlugin", (tit.empty() ? W16(nombre) : tit).c_str(), es, px_ == INT_MIN ? q.left + 260 : px_, py_ == INT_MIN ? q.top + 120 : py_, 400, 300, duena, nullptr, hi, nullptr); SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)this); BOOL osc = TRUE; DwmSetWindowAttribute(w, 20, &osc, sizeof osc); COLORREF bar = RGB(58, 52, 58); DwmSetWindowAttribute(w, 35, &bar, sizeof bar);
    vista->setFrame(this); if (auto e = como<IPlugViewContentScaleSupport>(vista)) e->setContentScaleFactor(GetDpiForWindow(w) / 96.f); ViewRect r; if (vista->getSize(&r) == kResultOk && r.getWidth() > 0) { ajusta = true; RECT a{0, 0, r.getWidth(), r.getHeight()}; AdjustWindowRectExForDpi(&a, es, FALSE, 0, GetDpiForWindow(w)); SetWindowPos(w, nullptr, 0, 0, a.right - a.left, a.bottom - a.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); ajusta = false; }
    if (vista->attached(w, kPlatformTypeHWND) != kResultOk) { vista = nullptr; DestroyWindow(w); w = nullptr; decir(L"error\t" + id() + L"\tNo se pudo abrir su ventana"); return; } Cola::E e; while (aUI.saca(e)) if (ed) ed->setParamNormalized(e.id, e.v); SetTimer(w, 1, 33, nullptr); ShowWindow(w, SW_SHOWNORMAL); SetForegroundWindow(w); decir(L"ventana\t" + id() + L"\t1");
  }
  int px_ = INT_MIN, py_ = INT_MIN;
  void cerrar() { ventana(false); fin = true; if (ida) SetEvent(ida); if (hilo) { WaitForSingleObject(hilo, 3000); CloseHandle(hilo); } if (c) c->listo = 0; parar(); if (ed) ed->setComponentHandler(nullptr); ap = nullptr; ed = nullptr; co = nullptr; pr = nullptr; if (c) UnmapViewOfFile(c); for (HANDLE h : {map, ida, vuelta}) if (h) CloseHandle(h); }
  wstring controles() { wstring s; if (ed) for (int32 k = 0, m = ed->getParameterCount(); k < m && k < 4000; k++) { ParameterInfo p{}; if (ed->getParameterInfo(k, p) == kResultOk && (p.flags & ParameterInfo::kCanAutomate) && !(p.flags & ParameterInfo::kIsHidden)) s += L"\n" + std::to_wstring(p.id) + L"\t" + limpio(wstring((wchar_t *)p.title)) + L"\t" + std::to_wstring(ed->getParamNormalized(p.id)); } return s; }
};
static std::map<int, std::unique_ptr<Plug>> ps;

static void orden(const wstring &s) {
  std::vector<wstring> a; size_t i = 0; while (true) { size_t j = s.find(L'\t', i); a.push_back(s.substr(i, j == wstring::npos ? j : j - i)); if (j == wstring::npos) break; i = j + 1; } if (a.size() < 2) return; int n = _wtoi(a[1].c_str());
  if (a[0] == L"abrir" && a.size() > 4) { auto old = ps.find(n); if (old != ps.end()) { old->second->cerrar(); ps.erase(old); } auto p = std::make_unique<Plug>(); p->n = n; wstring e; if (!p->abrir(a[2], a[3], a[4], e)) { p->cerrar(); decir(L"error\t" + a[1] + L"\t" + e); return; } decir(L"listo\t" + a[1] + L"\t" + std::to_wstring(p->c->latencia.load()) + L"\t" + (p->instr ? L"1" : L"0") + L"\t" + limpio(W16(p->nombre)) + L"\t" + (p->nexp ? L"nota" : p->pbend != kNoParamId ? L"bend" : L"no")); ps[n] = std::move(p); return; }
  auto p = ps.find(n); if (p == ps.end()) return; if (a[0] == L"cerrar") { p->second->cerrar(); ps.erase(p); }
  else if (a[0] == L"ventana") p->second->ventana(a.size() < 3 || a[2] != L"0", a.size() > 3 ? a[3] : L""); else if (a[0] == L"estado") decir(L"estado\t" + a[1] + L"\t" + b64(p->second->sacar())); else if (a[0] == L"controles") decir(L"controles\t" + a[1] + p->second->controles());
  else if (a[0] == L"control" && a.size() > 3) { double v = _wtof(a[3].c_str()); ParamID k = (ParamID)_wtoi64(a[2].c_str()); p->second->aDSP.pon(k, v); if (p->second->ed) p->second->ed->setParamNormalized(k, v); }
}
static LRESULT CALLBACK oculta(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_COPYDATA) { auto c = (COPYDATASTRUCT *)l; if (c->dwData == 2 && (HWND)w == pulso && c->cbData >= 2) { auto s = new wstring((const wchar_t *)c->lpData, c->cbData / 2 - 1); PostMessageW(h, WM_VST, 9, (LPARAM)s); } return TRUE; } // se atiende después: así Pulso nunca espera a un plugin
  if (m == WM_VST) { if (w == 9) { std::unique_ptr<wstring> s((wstring *)l); orden(*s); } else if (w == 5) { auto p = ps.find((int)l); if (p != ps.end() && p->second->repara) p->second->reiniciar(); } else for (auto &p : ps) if (p.second->w) SetWindowPos(p.second->w, w ? HWND_TOPMOST : HWND_NOTOPMOST, 0, 0, 0, 0, SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE); return 0; }
  if (m == WM_CLOSE) { for (auto &p : ps) p.second->cerrar(); ps.clear(); PostQuitMessage(0); return 0; } return DefWindowProcW(h, m, w, l);
}
static void salirSinPulso(DWORD pid) { HANDLE h = OpenProcess(SYNCHRONIZE, FALSE, pid); if (h) CreateThread(nullptr, 0, [](LPVOID p) -> DWORD { WaitForSingleObject((HANDLE)p, INFINITE); PostMessageW(yo, WM_CLOSE, 0, 0); Sleep(5000); ExitProcess(0); }, h, 0, nullptr); }

int WINAPI wWinMain(HINSTANCE h, HINSTANCE, PWSTR, int) {
  hi = h; SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if (FAILED(OleInitialize(nullptr))) return 1; int n = 0; LPWSTR *a = CommandLineToArgvW(GetCommandLineW(), &n); if (n < 4) return 2; ruta = a[2]; HostApplication app; PluginContextFactory::instance().setPluginContext(&app); string err;
  if (!wcscmp(a[1], L"--revisar")) { string o; modulo = VST3::Hosting::Module::create(U8(ruta), err); if (!modulo) o = err.find("193") != string::npos ? "X\tNo es de 64 bits o está dañado\n" : "X\tNo se pudo cargar\n"; else { auto &f = modulo->getFactory(); f.setHostContext(&app); for (auto &k : f.classInfos()) if (k.category() == kVstAudioEffectClass) o += "C\t" + k.ID().toString() + "\t" + limpio(k.name()) + "\t" + limpio(k.vendor().empty() ? f.info().vendor() : k.vendor()) + "\t" + limpio(k.version()) + "\t" + limpio(k.subCategoriesString()) + "\n"; if (o.empty()) o = "X\tNo trae plugins de audio\n"; } FILE *q = nullptr; if (!_wfopen_s(&q, a[3], L"wb") && q) { fwrite(o.data(), 1, o.size(), q); fclose(q); } ExitProcess(0); } // sin despedidas: hay plugins que fallan al cerrar
  if (n < 5) return 2; pulso = (HWND)(UINT_PTR)_wcstoui64(a[3], nullptr, 10); WNDCLASSW w{}; w.lpfnWndProc = oculta; w.hInstance = h; w.lpszClassName = L"PulsoVstOculta"; RegisterClassW(&w); w.lpfnWndProc = Plug::proc; w.lpszClassName = L"PulsoPlugin"; w.hCursor = LoadCursor(nullptr, IDC_ARROW); w.hIcon = LoadIconW(h, MAKEINTRESOURCEW(1)); w.style = CS_DBLCLKS; RegisterClassW(&w);
  yo = CreateWindowExW(0, L"PulsoVstOculta", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, h, nullptr); duena = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, h, nullptr); salirSinPulso((DWORD)_wtoi(a[4])); modulo = VST3::Hosting::Module::create(U8(ruta), err); if (!modulo) return 3; modulo->getFactory().setHostContext(&app); decir(L"hola\t" + std::to_wstring((unsigned long long)(UINT_PTR)yo) + L"\t" + ruta);
  MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } ExitProcess(0);
}
