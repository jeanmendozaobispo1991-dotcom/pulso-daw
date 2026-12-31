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
#include "pluginterfaces/vst/ivstcontextmenu.h"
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
// teclas de la PC que el usuario puso como notas: pasan a Pulso aunque esta ventana tenga el foco. Las demás siguen siendo del plugin
/* ventanas flotantes de Pulso, en píxeles de su pantalla, con la hora en que se tocaron */
struct Tapa { double t; RECT r; }; static std::vector<Tapa> tapas; static double ahora() { FILETIME f; GetSystemTimeAsFileTime(&f); return (double)((((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime) / 10000ull) - 11644473600000.0; }
static bool tecN[512], tecA[512]; static HHOOK gancho; static void tecPasa(int k, bool a) { tecA[k] = a; PostMessageW(pulso, WM_VST, 7, k | (a ? 0x10000 : 0)); } static void tecSuelta() { for (int k = 0; k < 512; k++) if (tecA[k]) tecPasa(k, false); }
static LRESULT CALLBACK teclado(int n, WPARAM w, LPARAM l) {
  if (n != HC_ACTION) return CallNextHookEx(gancho, n, w, l); int k = (int)(l >> 16 & 0x1FF); bool sube = (l & 0x80000000) != 0; if (sube && tecA[k]) { tecPasa(k, false); return 1; } if (!tecN[k] || sube || GetKeyState(VK_CONTROL) < 0 || GetKeyState(VK_MENU) < 0) return CallNextHookEx(gancho, n, w, l);
  wchar_t c[32] = L""; if (HWND f = GetFocus()) GetClassNameW(f, c, 32); if (!_wcsicmp(c, L"Edit")) return CallNextHookEx(gancho, n, w, l); if (!tecA[k]) tecPasa(k, true); return 1;
}
static bool grabando = false; // Pulso está grabando movimientos de perillas
struct Plug;
// menú de una perilla: las opciones de Pulso van puestas desde el inicio, porque algunos plugins las leen y las muestran en su propio menú
struct Accion : IContextMenuTarget {
  Plug *p; ParamID id; int k; std::atomic<int32> n{1}; Accion(Plug *a, ParamID i, int q) : p(a), id(i), k(q) {} virtual ~Accion() {}
  tresult PLUGIN_API queryInterface(const TUID i, void **o) override { if (FUnknownPrivate::iidEqual(i, IContextMenuTarget::iid) || FUnknownPrivate::iidEqual(i, FUnknown::iid)) { addRef(); *o = static_cast<IContextMenuTarget *>(this); return kResultOk; } *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return ++n; } uint32 PLUGIN_API release() override { int32 q = --n; if (!q) delete this; return q; }
  tresult PLUGIN_API executeMenuItem(int32) override;
};
struct Menu : IContextMenu {
  Plug *p; std::vector<std::pair<Item, IPtr<IContextMenuTarget>>> it; std::atomic<int32> n{1};
  Menu(Plug *a, const ParamID *i) : p(a) { if (i) { pon(L"Automatizar en Pulse Stage", *i, 1); pon(grabando ? L"Parar grabación" : L"Grabar movimiento en Pulso", *i, 2); } }
  void pon(const wchar_t *t, ParamID i, int k) { Item q{}; for (int j = 0; t[j] && j < 127; j++) q.name[j] = (TChar)t[j]; q.tag = 900000 + k; it.push_back({q, owned<IContextMenuTarget>(new Accion(p, i, k))}); } virtual ~Menu() {}
  tresult PLUGIN_API queryInterface(const TUID i, void **o) override { if (FUnknownPrivate::iidEqual(i, IContextMenu::iid) || FUnknownPrivate::iidEqual(i, FUnknown::iid)) { addRef(); *o = static_cast<IContextMenu *>(this); return kResultOk; } *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return ++n; } uint32 PLUGIN_API release() override { int32 k = --n; if (!k) delete this; return k; }
  int32 PLUGIN_API getItemCount() override { return (int32)it.size(); }
  tresult PLUGIN_API getItem(int32 i, Item &o, IContextMenuTarget **t) override { if (i < 0 || i >= (int32)it.size()) return kInvalidArgument; o = it[i].first; if (t) *t = it[i].second; return kResultOk; }
  tresult PLUGIN_API addItem(const Item &i, IContextMenuTarget *t) override { it.push_back({i, IPtr<IContextMenuTarget>(t)}); return kResultOk; }
  tresult PLUGIN_API removeItem(const Item &i, IContextMenuTarget *t) override { for (size_t k = 0; k < it.size(); k++) if (it[k].first.tag == i.tag && it[k].second.get() == t) { it.erase(it.begin() + k); return kResultOk; } return kResultFalse; }
  tresult PLUGIN_API popup(UCoord x, UCoord y) override;
};
struct Plug : IComponentHandler, IComponentHandler3, IPlugFrame {
  int n = 0; Caja *c = nullptr; HANDLE map = nullptr, ida = nullptr, vuelta = nullptr, hilo = nullptr; std::atomic<bool> fin{false}, repara{false}; string nombre;
  IPtr<PlugProvider> pr; IPtr<IComponent> co; IPtr<IEditController> ed; IPtr<IAudioProcessor> ap; IPtr<IPlugView> vista; HWND w = nullptr; bool ajusta = false, instr = false, nexp = false; int32 ni = 0, no = 0; Cola aDSP, aUI; ULONGLONG ult = 0; ParamID ultId = 0; ParamID pbend = kNoParamId;
  tresult PLUGIN_API queryInterface(const TUID i, void **o) override { if (FUnknownPrivate::iidEqual(i, IComponentHandler::iid) || FUnknownPrivate::iidEqual(i, FUnknown::iid)) { *o = static_cast<IComponentHandler *>(this); return kResultOk; } if (FUnknownPrivate::iidEqual(i, IComponentHandler3::iid)) { *o = static_cast<IComponentHandler3 *>(this); return kResultOk; } if (FUnknownPrivate::iidEqual(i, IPlugFrame::iid)) { *o = static_cast<IPlugFrame *>(this); return kResultOk; } *o = nullptr; return kNoInterface; }
  uint32 PLUGIN_API addRef() override { return 1000; } uint32 PLUGIN_API release() override { return 1000; }
  wstring id() const { return std::to_wstring(n); }
  IContextMenu *PLUGIN_API createContextMenu(IPlugView *, const ParamID *i) override { if (i) toca(*i, ed ? ed->getParamNormalized(*i) : 0); return new Menu(this, i); }
  // ---- barra de abajo: la última perilla que tocaste, lista para automatizar ----
  ParamID bId = kNoParamId; double bV = 0; RECT bA{}, bG{}; HWND hv = nullptr; int ex(int v) const { return MulDiv(v, w ? GetDpiForWindow(w) : 96, 96); } int bor() const { return ex(4); } int tit() const { return ex(31); } /* borde y título propios */ int barra() const { return w ? MulDiv(32, GetDpiForWindow(w), 96) : 32; }
  void toca(ParamID i, double v) { bool nu = i != bId; bId = i; bV = v; if (w) { RECT r; GetClientRect(w, &r); r.bottom -= bor(); r.top = r.bottom - barra(); r.right -= bor(); if (!nu) r.right = bA.left ? bor() + bA.left : r.right; InvalidateRect(w, &r, FALSE); } }
  wstring nombreDe(ParamID i) { if (ed && noms.empty()) for (int32 k = 0, m = ed->getParameterCount(); k < m; k++) { ParameterInfo p{}; if (ed->getParameterInfo(k, p) == kResultOk) noms[p.id] = limpio(wstring((wchar_t *)p.title)); } auto z = noms.find(i); return z == noms.end() ? L"" : z->second; }
  void automatiza(ParamID i) { if (i == kNoParamId || !ed) return; decir(L"auto\t" + id() + L"\t" + std::to_wstring(i) + L"\t" + std::to_wstring(ed->getParamNormalized(i)) + L"\t" + nombreDe(i)); }
  void graba() { decir(L"graba\t" + id()); }
  void pintaBarra() {
    PAINTSTRUCT ps; HDC d0 = BeginPaint(w, &ps); RECT c; GetClientRect(w, &c); marco(d0, c); int h = barra(), W = c.right - 2 * bor(); if (W < 1) W = 1; double e = GetDpiForWindow(w) / 96.; HDC d = CreateCompatibleDC(d0); HBITMAP b = CreateCompatibleBitmap(d0, W, h); HGDIOBJ ob = SelectObject(d, b); auto caja = [&](RECT r, COLORREF k, COLORREF bo) { HBRUSH q = CreateSolidBrush(k); HPEN p = CreatePen(PS_SOLID, 1, bo); HGDIOBJ a = SelectObject(d, q), f = SelectObject(d, p); int o = (int)(8 * e); RoundRect(d, r.left, r.top, r.right, r.bottom, o, o); SelectObject(d, a); SelectObject(d, f); DeleteObject(q); DeleteObject(p); };
    RECT t{0, 0, W, h}; HBRUSH f = CreateSolidBrush(RGB(34, 33, 41)); FillRect(d, &t, f); DeleteObject(f); SetBkMode(d, TRANSPARENT); HFONT n = CreateFontW(-(int)(12.5 * e), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"), g = CreateFontW(-(int)(12.5 * e), 0, 0, 0, FW_SEMIBOLD, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); HGDIOBJ of = SelectObject(d, g);
    const wchar_t *tg = grabando ? L"Parar" : L"Grabar movimiento", *ta = L"Automatizar"; SIZE z; int pad = (int)(10 * e), y0 = (int)(4 * e), y1 = h - (int)(4 * e); GetTextExtentPoint32W(d, tg, (int)wcslen(tg), &z); bG = {W - pad - z.cx - pad * 2, y0, W - pad, y1}; GetTextExtentPoint32W(d, ta, (int)wcslen(ta), &z); bA = {bG.left - (int)(6 * e) - z.cx - pad * 2, y0, bG.left - (int)(6 * e), y1}; bool hay = bId != kNoParamId;
    if (hay) { caja(bA, RGB(51, 46, 73), RGB(82, 72, 122)); SetTextColor(d, RGB(195, 182, 255)); DrawTextW(d, ta, -1, &bA, DT_CENTER | DT_VCENTER | DT_SINGLELINE); } caja(bG, grabando ? RGB(229, 53, 47) : RGB(61, 36, 43), RGB(112, 48, 54)); SetTextColor(d, grabando ? RGB(255, 255, 255) : RGB(255, 154, 148)); DrawTextW(d, tg, -1, &bG, DT_CENTER | DT_VCENTER | DT_SINGLELINE);
    RECT q{pad, 0, (hay ? bA.left : bG.left) - pad, h}; if (hay) { wstring s = nombreDe(bId); SetTextColor(d, RGB(240, 236, 246)); DrawTextW(d, s.c_str(), -1, &q, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); GetTextExtentPoint32W(d, s.c_str(), (int)s.size(), &z); q.left += z.cx + pad; String128 v{}; wstring u; if (ed && ed->getParamStringByValue(bId, bV, v) == kResultOk) u = limpio(wstring((wchar_t *)v)); if (u.empty()) u = std::to_wstring((int)(bV * 100 + .5)) + L" %"; SelectObject(d, n); SetTextColor(d, RGB(154, 149, 164)); if (q.left < q.right) DrawTextW(d, u.c_str(), -1, &q, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS | DT_NOPREFIX); }
    else { SelectObject(d, n); SetTextColor(d, RGB(154, 149, 164)); DrawTextW(d, L"Mueve una perilla para automatizarla", -1, &q, DT_VCENTER | DT_SINGLELINE | DT_END_ELLIPSIS); }
    BitBlt(d0, bor(), c.bottom - bor() - h, W, h, d, 0, 0, SRCCOPY); SelectObject(d, of); SelectObject(d, ob); DeleteObject(n); DeleteObject(g); DeleteObject(b); DeleteDC(d); EndPaint(w, &ps); }
  void clicBarra(int x, int y) { RECT c; GetClientRect(w, &c); if (y < tit()) { if (x >= c.right - ex(46)) PostMessageW(w, WM_CLOSE, 0, 0); return; } POINT p{x - bor(), y - (c.bottom - bor() - barra())}; if (bId != kNoParamId && PtInRect(&bA, p)) automatiza(bId); else if (PtInRect(&bG, p)) graba(); }
  // el usuario mueve una perilla en la ventana del plugin
  tresult PLUGIN_API beginEdit(ParamID i) override { double v = ed ? ed->getParamNormalized(i) : 0; toca(i, v); avisar(i, L"toma", v); return kResultOk; }
  tresult PLUGIN_API performEdit(ParamID i, ParamValue v) override { aDSP.pon(i, v); ULONGLONG t = GetTickCount64(); if (t - ult > 25 || i != ultId) { ult = t; ultId = i; toca(i, v); avisar(i, L"mueve", v); } return kResultOk; }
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
  double sello = 0; std::vector<RECT> hueco;
  void frente() { sello = ahora(); recorta(); decir(L"frente\t" + id()); }
  // lo que tapa una ventana de Pulso tocada después se quita de esta: se ve detrás, y tocarla la trae de vuelta
  void recorta() {
    if (!w) return; RECT q; GetWindowRect(w, &q); POINT o{0, 0}; std::vector<RECT> v; if (!IsIconic(pulso) && ClientToScreen(pulso, &o)) for (auto &t : tapas) if (t.t > sello) { RECT a = t.r, b; OffsetRect(&a, o.x, o.y); if (IntersectRect(&b, &a, &q)) { OffsetRect(&b, -q.left, -q.top); v.push_back(b); } }
    if (v.size() == hueco.size() && (v.empty() || !memcmp(v.data(), hueco.data(), v.size() * sizeof(RECT)))) return;
    hueco = v; HRGN g = nullptr; if (v.size()) { g = CreateRectRgn(0, 0, q.right - q.left, q.bottom - q.top); for (auto &b : v) { HRGN z = CreateRectRgnIndirect(&b); CombineRgn(g, g, z, RGN_DIFF); DeleteObject(z); } }
    SetWindowRgn(w, g, TRUE);
  }
  void marco(HDC d, const RECT &c) {
    int b = bor(), t = tit(), h = barra(); bool act = GetForegroundWindow() == w; HBRUSH f = CreateSolidBrush(act ? RGB(42, 41, 48) : RGB(32, 31, 37)); RECT z[4] = {{0, 0, c.right, t}, {0, t, b, c.bottom}, {c.right - b, t, c.right, c.bottom}, {b, c.bottom - b, c.right - b, c.bottom}}; for (auto &r : z) FillRect(d, &r, f); DeleteObject(f); HBRUSH l = CreateSolidBrush(RGB(86, 83, 95)); FrameRect(d, &c, l); DeleteObject(l);
    int k = ex(16); if (HICON i = (HICON)GetClassLongPtrW(w, GCLP_HICON)) DrawIconEx(d, ex(9), (t - k) / 2, i, k, k, 0, nullptr, DI_NORMAL); HFONT q = CreateFontW(-ex(13), 0, 0, 0, 600, 0, 0, 0, DEFAULT_CHARSET, 0, 0, CLEARTYPE_QUALITY, 0, L"Segoe UI"); HGDIOBJ v = SelectObject(d, q); SetBkMode(d, TRANSPARENT); SetTextColor(d, act ? RGB(240, 236, 245) : RGB(160, 155, 170)); wchar_t s[200]; int n = GetWindowTextW(w, s, 200); RECT r{ex(32), 0, c.right - ex(50), t}; DrawTextW(d, s, n, &r, DT_SINGLELINE | DT_VCENTER | DT_END_ELLIPSIS | DT_NOPREFIX); SelectObject(d, v); DeleteObject(q);
    HPEN p = CreatePen(PS_SOLID, ex(1), act ? RGB(230, 226, 236) : RGB(160, 155, 170)); v = SelectObject(d, p); int x = c.right - ex(23), y = t / 2, m = ex(5); MoveToEx(d, x - m, y - m, nullptr); LineTo(d, x + m + 1, y + m + 1); MoveToEx(d, x + m, y - m, nullptr); LineTo(d, x - m - 1, y + m + 1); SelectObject(d, v); DeleteObject(p); (void)h;
  }
  LRESULT donde(LPARAM l) { POINT p{(short)LOWORD(l), (short)HIWORD(l)}; ScreenToClient(w, &p); RECT c; GetClientRect(w, &c); int b = ex(5); if ((GetWindowLongW(w, GWL_STYLE) & WS_THICKFRAME) && !IsZoomed(w)) { bool i = p.x < b, d = p.x >= c.right - b, a = p.y < b, f = p.y >= c.bottom - b; if (a) return i ? HTTOPLEFT : d ? HTTOPRIGHT : HTTOP; if (f) return i ? HTBOTTOMLEFT : d ? HTBOTTOMRIGHT : HTBOTTOM; if (i) return HTLEFT; if (d) return HTRIGHT; } return p.y < tit() && p.x < c.right - ex(46) ? HTCAPTION : HTCLIENT; }
  static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
    Plug *p = (Plug *)GetWindowLongPtrW(h, GWLP_USERDATA); if (p) switch (m) {
      case WM_SIZE: if (w != SIZE_MINIMIZED) { int al = HIWORD(l) - p->barra() - p->tit() - p->bor(), an = LOWORD(l) - 2 * p->bor(); if (al < 1) al = 1; if (an < 1) an = 1; if (p->hv) SetWindowPos(p->hv, nullptr, p->bor(), p->tit(), an, al, SWP_NOZORDER | SWP_NOACTIVATE); if (p->vista && !p->ajusta && p->vista->canResize() == kResultTrue) { ViewRect r(0, 0, an, al); p->vista->onSize(&r); } InvalidateRect(h, nullptr, FALSE); } return 0;
      case WM_NCCALCSIZE: if (w) return 0; break; case WM_NCPAINT: return 0; case WM_NCACTIVATE: { RECT r; GetClientRect(h, &r); InvalidateRect(h, &r, FALSE); return TRUE; } case WM_NCHITTEST: return p->donde(l);
      case WM_GETMINMAXINFO: { auto x = (MINMAXINFO *)l; MONITORINFO o{sizeof o}; GetMonitorInfoW(MonitorFromWindow(h, MONITOR_DEFAULTTONEAREST), &o); x->ptMaxPosition = {o.rcWork.left - o.rcMonitor.left, o.rcWork.top - o.rcMonitor.top}; x->ptMaxSize = {o.rcWork.right - o.rcWork.left, o.rcWork.bottom - o.rcWork.top}; return 0; }
      case WM_PAINT: p->pintaBarra(); return 0; case WM_LBUTTONDOWN: p->clicBarra((short)LOWORD(l), (short)HIWORD(l)); return 0;
      case WM_SIZING: if (p->vista && p->vista->canResize() == kResultTrue) { RECT *r = (RECT *)l; int dx = 2 * p->bor(), dy = p->tit() + p->bor() + p->barra(); ViewRect v(0, 0, r->right - r->left - dx, r->bottom - r->top - dy); if (p->vista->checkSizeConstraint(&v) == kResultTrue) { if (w == WMSZ_LEFT || w == WMSZ_TOPLEFT || w == WMSZ_BOTTOMLEFT) r->left = r->right - v.getWidth() - dx; else r->right = r->left + v.getWidth() + dx; if (w == WMSZ_TOP || w == WMSZ_TOPLEFT || w == WMSZ_TOPRIGHT) r->top = r->bottom - v.getHeight() - dy; else r->bottom = r->top + v.getHeight() + dy; } return TRUE; } break;
      case WM_TIMER: { p->recorta(); Cola::E e; int k = 0; while (k++ < 512 && p->aUI.saca(e)) if (p->ed) p->ed->setParamNormalized(e.id, e.v); return 0; }
      case WM_CLOSE: p->ventana(false); return 0; case WM_ERASEBKGND: return 1;
      case WM_ACTIVATE: if (LOWORD(w) == WA_INACTIVE) tecSuelta(); else p->frente(); break;
      case WM_ACTIVATEAPP: PostMessageW(pulso, WM_VST, 3, w); break; }
    return DefWindowProcW(h, m, w, l);
  }
  tresult PLUGIN_API resizeView(IPlugView *v, ViewRect *r) override { if (!w || !r) return kInvalidArgument; ajusta = true; RECT a{0, 0, r->getWidth() + 2 * bor(), r->getHeight() + barra() + tit() + bor()}; SetWindowPos(w, nullptr, 0, 0, a.right - a.left, a.bottom - a.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE); ajusta = false; v->onSize(r); return kResultTrue; }
  void ventana(bool abre, const wstring &nom = L"") {
    if (!abre) { if (w) { RECT r; GetWindowRect(w, &r); px_ = r.left; py_ = r.top; } if (vista) { vista->setFrame(nullptr); vista->removed(); vista = nullptr; } if (w) { bool mio = GetForegroundWindow() == w; DestroyWindow(w); w = hv = nullptr; if (mio) SetForegroundWindow(pulso); decir(L"ventana\t" + id() + L"\t0"); } return; } // al cerrarla, el teclado vuelve a Pulso
    if (w) { ShowWindow(w, SW_SHOWNORMAL); SetForegroundWindow(w); frente(); return; } if (!ed) { decir(L"error\t" + id() + L"\tEste plugin no tiene ventana propia"); return; } vista = owned(ed->createView(ViewType::kEditor)); if (!vista || vista->isPlatformTypeSupported(kPlatformTypeHWND) != kResultTrue) { vista = nullptr; decir(L"error\t" + id() + L"\tEste plugin no tiene ventana propia"); return; }
    bool can = vista->canResize() == kResultTrue; DWORD es = WS_POPUP | WS_SYSMENU | WS_CLIPCHILDREN | (can ? WS_THICKFRAME | WS_MAXIMIZEBOX : 0); RECT q; GetWindowRect(pulso, &q); w = CreateWindowExW(WS_EX_TOPMOST, L"PulsoPlugin", (nom.empty() ? W16(nombre) : nom).c_str(), es, px_ == INT_MIN ? q.left + 260 : px_, py_ == INT_MIN ? q.top + 120 : py_, 400, 300, duena, nullptr, hi, nullptr); sello = ahora(); hueco.clear(); SetWindowLongPtrW(w, GWLP_USERDATA, (LONG_PTR)this); BOOL osc = TRUE; DwmSetWindowAttribute(w, 20, &osc, sizeof osc); COLORREF bar = RGB(42, 41, 48); DwmSetWindowAttribute(w, 35, &bar, sizeof bar); hv = CreateWindowExW(0, L"PulsoVista", L"", WS_CHILD | WS_VISIBLE | WS_CLIPCHILDREN, 0, 0, 400, 260, w, nullptr, hi, nullptr);
    vista->setFrame(this); if (auto e = como<IPlugViewContentScaleSupport>(vista)) e->setContentScaleFactor(GetDpiForWindow(w) / 96.f); ViewRect r; if (vista->getSize(&r) == kResultOk && r.getWidth() > 0) { ajusta = true; RECT a{0, 0, r.getWidth() + 2 * bor(), r.getHeight() + barra() + tit() + bor()}; SetWindowPos(w, nullptr, 0, 0, a.right - a.left, a.bottom - a.top, SWP_NOMOVE | SWP_NOZORDER | SWP_NOACTIVATE | SWP_FRAMECHANGED); ajusta = false; }
    if (vista->attached(hv, kPlatformTypeHWND) != kResultOk) { vista = nullptr; DestroyWindow(w); w = hv = nullptr; decir(L"error\t" + id() + L"\tNo se pudo abrir su ventana"); return; } Cola::E e; while (aUI.saca(e)) if (ed) ed->setParamNormalized(e.id, e.v); SetTimer(w, 1, 33, nullptr); ShowWindow(w, SW_SHOWNORMAL); SetForegroundWindow(w); decir(L"ventana\t" + id() + L"\t1");
  }
  int px_ = INT_MIN, py_ = INT_MIN;
  void cerrar() { ventana(false); fin = true; if (ida) SetEvent(ida); if (hilo) { WaitForSingleObject(hilo, 3000); CloseHandle(hilo); } if (c) c->listo = 0; parar(); if (ed) ed->setComponentHandler(nullptr); ap = nullptr; ed = nullptr; co = nullptr; pr = nullptr; if (c) UnmapViewOfFile(c); for (HANDLE h : {map, ida, vuelta}) if (h) CloseHandle(h); }
  wstring controles() { wstring s; if (ed) for (int32 k = 0, m = ed->getParameterCount(); k < m && k < 4000; k++) { ParameterInfo p{}; if (ed->getParameterInfo(k, p) == kResultOk && (p.flags & ParameterInfo::kCanAutomate) && !(p.flags & ParameterInfo::kIsHidden)) s += L"\n" + std::to_wstring(p.id) + L"\t" + limpio(wstring((wchar_t *)p.title)) + L"\t" + std::to_wstring(ed->getParamNormalized(p.id)); } return s; }
};
static std::map<int, std::unique_ptr<Plug>> ps;
tresult PLUGIN_API Accion::executeMenuItem(int32) { if (k == 1) p->automatiza(id); else p->graba(); return kResultOk; }
tresult PLUGIN_API Menu::popup(UCoord x, UCoord y) {
  if (!p->hv) return kResultFalse; IPtr<IContextMenu> vive(this); HMENU m = CreatePopupMenu(), a = m; std::vector<HMENU> pila; auto item = [&](UINT f, UINT_PTR k, const wchar_t *t) { AppendMenuW(a, f, k, t); };
  for (size_t i = 0; i < it.size(); i++) { auto &q = it[i].first; int32 f = q.flags; if ((f & Item::kIsGroupStart) == Item::kIsGroupStart) { HMENU h = CreatePopupMenu(); AppendMenuW(a, MF_POPUP, (UINT_PTR)h, (wchar_t *)q.name); pila.push_back(a); a = h; } else if ((f & Item::kIsGroupEnd) == Item::kIsGroupEnd) { if (pila.size()) { a = pila.back(); pila.pop_back(); } } else if (f & Item::kIsSeparator) item(MF_SEPARATOR, 0, nullptr); else item(MF_STRING | (f & Item::kIsDisabled ? MF_DISABLED | MF_GRAYED : 0) | (f & Item::kIsChecked ? MF_CHECKED : 0), 10 + i, (wchar_t *)q.name); }
  POINT c{(LONG)x, (LONG)y}; ClientToScreen(p->hv, &c); UINT k = TrackPopupMenu(m, TPM_RETURNCMD | TPM_RIGHTBUTTON, c.x, c.y, 0, p->w, nullptr); DestroyMenu(m); if (k >= 10 && k - 10 < it.size()) { auto t = it[k - 10].second; if (t) t->executeMenuItem(it[k - 10].first.tag); } return kResultOk;
}

static void orden(const wstring &s) {
  std::vector<wstring> a; size_t i = 0; while (true) { size_t j = s.find(L'\t', i); a.push_back(s.substr(i, j == wstring::npos ? j : j - i)); if (j == wstring::npos) break; i = j + 1; } if (a[0] == L"teclas") { memset(tecN, 0, sizeof tecN); for (size_t q = 1; q < a.size(); q++) { int k = _wtoi(a[q].c_str()); if (k > 0 && k < 512) tecN[k] = true; } if (a.size() < 2) tecSuelta(); if (a.size() > 1 && !gancho) gancho = SetWindowsHookExW(WH_KEYBOARD, teclado, nullptr, GetCurrentThreadId()); if (a.size() < 2 && gancho) { UnhookWindowsHookEx(gancho); gancho = nullptr; } return; }
  if (a[0] == L"tapas") { tapas.clear(); for (size_t q = 1; q < a.size(); q++) { double t; long x, y, z, h; if (swscanf_s(a[q].c_str(), L"%lf,%ld,%ld,%ld,%ld", &t, &x, &y, &z, &h) == 5) tapas.push_back({t, {x, y, z, h}}); } for (auto &q : ps) q.second->recorta(); return; }
  if (a.size() < 2) return; int n = _wtoi(a[1].c_str()); if (a[0] == L"grabando") { grabando = a.size() > 2 && a[2] == L"1"; for (auto &q : ps) if (q.second->w) InvalidateRect(q.second->w, nullptr, FALSE); return; }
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
  { PROCESS_POWER_THROTTLING_STATE e = {PROCESS_POWER_THROTTLING_CURRENT_VERSION, PROCESS_POWER_THROTTLING_EXECUTION_SPEED, 0}; SetProcessInformation(GetCurrentProcess(), ProcessPowerThrottling, &e, sizeof e); } // sin ventana a la vista Windows lo trataría como programa dormido y el sonido llegaría tarde
  hi = h; SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX); SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if (FAILED(OleInitialize(nullptr))) return 1; int n = 0; LPWSTR *a = CommandLineToArgvW(GetCommandLineW(), &n); if (n < 4) return 2; ruta = a[2]; HostApplication app; PluginContextFactory::instance().setPluginContext(&app); string err;
  if (wcscmp(a[1], L"--revisar")) SetPriorityClass(GetCurrentProcess(), ABOVE_NORMAL_PRIORITY_CLASS); if (!wcscmp(a[1], L"--revisar")) { string o; modulo = VST3::Hosting::Module::create(U8(ruta), err); if (!modulo) o = err.find("193") != string::npos ? "X\tNo es de 64 bits o está dañado\n" : "X\tNo se pudo cargar\n"; else { auto &f = modulo->getFactory(); f.setHostContext(&app); for (auto &k : f.classInfos()) if (k.category() == kVstAudioEffectClass) o += "C\t" + k.ID().toString() + "\t" + limpio(k.name()) + "\t" + limpio(k.vendor().empty() ? f.info().vendor() : k.vendor()) + "\t" + limpio(k.version()) + "\t" + limpio(k.subCategoriesString()) + "\n"; if (o.empty()) o = "X\tNo trae plugins de audio\n"; } FILE *q = nullptr; if (!_wfopen_s(&q, a[3], L"wb") && q) { fwrite(o.data(), 1, o.size(), q); fclose(q); } ExitProcess(0); } // sin despedidas: hay plugins que fallan al cerrar
  if (n < 5) return 2; pulso = (HWND)(UINT_PTR)_wcstoui64(a[3], nullptr, 10); WNDCLASSW w{}; w.lpfnWndProc = oculta; w.hInstance = h; w.lpszClassName = L"PulsoVstOculta"; RegisterClassW(&w); w.lpfnWndProc = Plug::proc; w.lpszClassName = L"PulsoPlugin"; w.hCursor = LoadCursor(nullptr, IDC_ARROW); w.hIcon = LoadIconW(h, MAKEINTRESOURCEW(1)); w.style = CS_DBLCLKS; RegisterClassW(&w); w.lpfnWndProc = DefWindowProcW; w.lpszClassName = L"PulsoVista"; w.hbrBackground = (HBRUSH)GetStockObject(BLACK_BRUSH); RegisterClassW(&w);
  yo = CreateWindowExW(0, L"PulsoVstOculta", L"", 0, 0, 0, 0, 0, HWND_MESSAGE, nullptr, h, nullptr); duena = CreateWindowExW(WS_EX_TOOLWINDOW, L"STATIC", L"", WS_POPUP, 0, 0, 0, 0, nullptr, nullptr, h, nullptr); salirSinPulso((DWORD)_wtoi(a[4])); modulo = VST3::Hosting::Module::create(U8(ruta), err); if (!modulo) return 3; modulo->getFactory().setHostContext(&app); decir(L"hola\t" + std::to_wstring((unsigned long long)(UINT_PTR)yo) + L"\t" + ruta);
  MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } ExitProcess(0);
}
