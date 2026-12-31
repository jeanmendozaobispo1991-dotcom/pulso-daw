#include "vstmotor.h"
#include "equipo.h"
#include "vstcaja.h"
#include "puente.h"
#include <shlobj.h>
#include <algorithm>
#include <condition_variable>
#include <cstdio>
#include <deque>
#include <ctime>
#include <map>
#include <memory>
#include <mutex>
#include <set>
#include <thread>
#include <vector>
using std::wstring; typedef std::vector<wstring> Lin;
struct Inst { Caja *c = nullptr; HANDLE map = nullptr, ida = nullptr, vuelta = nullptr, proc = nullptr; bool pend = false, muerto = false; VEv q[VE]; int nq = 0; wstring ruta; ~Inst() { if (c) UnmapViewOfFile(c); for (HANDLE h : {map, ida, vuelta, proc}) if (h) CloseHandle(h); } };
struct Casa { HANDLE proc = nullptr, espera = nullptr; HWND w = nullptr; DWORD pid = 0; std::vector<wstring> cola; }; // un proceso por archivo de plugin
static std::atomic<Inst *> ins[VMAX]; static std::map<wstring, Casa> casas; static HWND win; static wstring prog, dat; static void (*pag)(const wstring &); static double SRv = 48000; static int nom = 0; static std::atomic<uint32_t> tarde{0};
static std::vector<std::pair<ULONGLONG, Inst *>> tumba; // se liberan un rato después de que el audio dejó de usarlas
static std::mutex mb; static std::vector<wstring> avisos; static std::atomic<bool> buscando{false}, corta{false}, para{false}; static std::thread hb;

static Lin partir(const wstring &s, size_t max = 99) { Lin r; size_t i = 0; while (r.size() + 1 < max) { size_t j = s.find(L'\t', i); if (j == wstring::npos) break; r.push_back(s.substr(i, j - i)); i = j + 1; } r.push_back(s.substr(i)); return r; }

// ---- hilo de audio ----
static bool acabo(Inst *I, DWORD ms) { HANDLE h[2] = {I->vuelta, I->proc}; DWORD r = WaitForMultipleObjects(2, h, FALSE, I->c->fuera ? 5000 : ms); if (r == WAIT_OBJECT_0) { I->pend = false; return true; } if (r == WAIT_OBJECT_0 + 1) I->muerto = true; return false; }
static Inst *vivo(int i) { Inst *I = i < 0 || i >= VMAX ? nullptr : ins[i].load(std::memory_order_acquire); return I && !I->muerto && I->c->listo ? I : nullptr; }
static void evento(int i, int k, int off, int id, int n, double v) { Inst *I = vivo(i); if (!I) return; if (I->nq < VE) I->q[I->nq++] = {k, off, id, n, v}; else if (k == V_OFF) I->q[VE - 1] = {k, off, id, n, v}; }
static bool pedir(Inst *I, const VCtx &x) { if (I->pend && !acabo(I, 0)) { tarde++; return false; } Caja *c = I->c; memcpy(c->ev, I->q, I->nq * sizeof(VEv)); c->nEv = I->nq; I->nq = 0; c->tempo = x.tempo; c->ppq = x.ppq; c->tocando = x.tocando; c->muestra = x.muestra; c->pedido++; I->pend = true; SetEvent(I->ida); return true; }
static void tocar(int i, const VCtx &x) { Inst *I = vivo(i); if (I) pedir(I, x); } // los instrumentos trabajan en paralelo mientras el motor hace lo suyo
static void juntar(int i, float *L, float *R) { Inst *I = vivo(i); if (!I || !I->pend) return; if (!acabo(I, 6)) { tarde++; return; } for (int j = 0; j < VB; j++) { L[j] += I->c->out[0][j]; R[j] += I->c->out[1][j]; } }
static void efecto(int i, float *L, float *R, const VCtx &x) { Inst *I = vivo(i); if (!I) return; if (I->pend && !acabo(I, 0)) { tarde++; return; } memcpy(I->c->in[0], L, VB * 4); memcpy(I->c->in[1], R, VB * 4); if (!pedir(I, x)) return; if (!acabo(I, 6)) { tarde++; return; } memcpy(L, I->c->out[0], VB * 4); memcpy(R, I->c->out[1], VB * 4); }

// ---- pantalla ----
static void mandar(Casa &k, const wstring &s) { if (!k.w) { k.cola.push_back(s); return; } COPYDATASTRUCT c{2, (DWORD)((s.size() + 1) * 2), (void *)s.c_str()}; SendMessageTimeoutW(k.w, WM_COPYDATA, (WPARAM)win, (LPARAM)&c, SMTO_ABORTIFHUNG, 4000, nullptr); }
static void limpiarTumba() { ULONGLONG t = GetTickCount64(); for (size_t i = 0; i < tumba.size();) if (t - tumba[i].first > 2000) { delete tumba[i].second; tumba.erase(tumba.begin() + i); } else i++; }
static void quitar(int i) { Inst *I = i < 0 || i >= VMAX ? nullptr : ins[i].exchange(nullptr); if (!I) return; auto k = casas.find(I->ruta); if (k != casas.end()) mandar(k->second, L"cerrar\t" + std::to_wstring(i)); tumba.push_back({GetTickCount64(), I}); }
static VOID CALLBACK murio(PVOID p, BOOLEAN) { PostMessageW(win, WM_VST, 1, (LPARAM)(INT_PTR)p); }
static Casa *casa(const wstring &ruta) {
  auto it = casas.find(ruta); if (it != casas.end()) return &it->second; wchar_t h[64]; swprintf(h, 64, L"%llu %lu", (unsigned long long)(UINT_PTR)win, GetCurrentProcessId());
  wstring l = L"\"" + prog + L"\\PulsoVST.exe\" --abrir \"" + ruta + L"\" " + h; STARTUPINFOW s{sizeof s}; PROCESS_INFORMATION p{}; std::vector<wchar_t> b(l.begin(), l.end()); b.push_back(0); if (!CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, 0, nullptr, nullptr, &s, &p)) return nullptr;
  CloseHandle(p.hThread); Casa &k = casas[ruta]; k.proc = p.hProcess; k.pid = p.dwProcessId; RegisterWaitForSingleObject(&k.espera, p.hProcess, murio, (PVOID)(INT_PTR)p.dwProcessId, INFINITE, WT_EXECUTEONLYONCE); return &k;
}
static std::set<wstring> sabidas; // solo se abren archivos que salieron de la búsqueda en esta PC
static void abrir(const Lin &a) { // abrir, número, ruta, clase, estado
  if (!sabidas.count(a[2])) { pag(L"v\terror\t" + a[1] + L"\tNo está en esta PC"); return; }
  int i = _wtoi(a[1].c_str()); if (i < 0 || i >= VMAX) return; quitar(i); limpiarTumba(); Casa *k = casa(a[2]); if (!k) { pag(L"v\terror\t" + a[1] + L"\tNo se pudo iniciar el proceso de plugins"); return; }
  auto I = std::make_unique<Inst>(); I->ruta = a[2]; wchar_t n[96]; swprintf(n, 96, L"Local\\PulsoV.%lu.%d", GetCurrentProcessId(), ++nom); wstring N = n; I->map = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, 0, sizeof(Caja), N.c_str()); I->c = I->map ? (Caja *)MapViewOfFile(I->map, FILE_MAP_ALL_ACCESS, 0, 0, sizeof(Caja)) : nullptr; I->ida = CreateEventW(nullptr, FALSE, FALSE, (N + L".i").c_str()); I->vuelta = CreateEventW(nullptr, FALSE, FALSE, (N + L".v").c_str());
  if (!I->c || !I->ida || !I->vuelta || !DuplicateHandle(GetCurrentProcess(), k->proc, GetCurrentProcess(), &I->proc, 0, FALSE, DUPLICATE_SAME_ACCESS)) { pag(L"v\terror\t" + a[1] + L"\tWindows no dio memoria para el plugin"); return; }
  I->c->sr = SRv; I->c->tempo = 120; ins[i].store(I.release(), std::memory_order_release); mandar(*k, L"abrir\t" + a[1] + L"\t" + a[3] + L"\t" + N + L"\t" + (a.size() > 4 ? a[4] : L""));
}

// ---- búsqueda: cada archivo se revisa en un proceso aparte; si falla, no afecta a Pulso ----
static wstring carpetaDe(REFKNOWNFOLDERID id) { PWSTR p = nullptr; wstring r; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p; CoTaskMemFree(p); return r; }
// recorre una carpeta. En la búsqueda por toda la PC se saltan las de Windows, las temporales y las descargas: ahí no se instalan plugins
static ULONGLONG tAviso; static void aviso(const wstring &s);
static bool saltar(const wstring &n) { for (const wchar_t *x : {L"Windows", L"Windows.old", L"$Recycle.Bin", L"System Volume Information", L"Recovery", L"$WinREAgent", L"Temp", L"Package Cache", L"WindowsApps", L"node_modules", L"Downloads", L"Descargas", L"INetCache", L"WinSxS", L"hostedtoolcache", L"site-packages", L"Microsoft Visual Studio", L"Windows Kits"}) if (!_wcsicmp(n.c_str(), x)) return true; return false; }
static void juntarArchivos(const wstring &d, std::set<wstring> &o, int hondo = 0) {
  if (corta) return; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return;
  do { wstring n = f.cFileName; if (n == L"." || n == L"..") continue; if (n.size() > 5 && !_wcsicmp(n.c_str() + n.size() - 5, L".vst3")) o.insert(d + L"\\" + n); else if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && hondo < 6) juntarArchivos(d + L"\\" + n, o, hondo + 1); } while (FindNextFileW(h, &f)); FindClose(h); }
// el disco de los programas: varios hilos a la vez y primero las carpetas de arriba, que es donde suelen estar
struct Rastreo {
  std::mutex m; std::condition_variable hay; std::deque<std::pair<wstring, int>> cola; int activos = 0; std::set<wstring> ok; std::vector<std::thread> h;
  void hilo() {
    SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); std::unique_lock<std::mutex> l(m);
    while (true) { hay.wait(l, [&] { return !cola.empty() || !activos || corta || para; }); if (corta || para || cola.empty()) { hay.notify_all(); return; } auto [d, n] = cola.front(); cola.pop_front(); activos++; if (GetTickCount64() - tAviso > 250) { tAviso = GetTickCount64(); aviso(L"v\tmira\t" + d); } l.unlock();
      std::vector<wstring> sub, enc; WIN32_FIND_DATAW f; HANDLE q = FindFirstFileExW((d + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (q != INVALID_HANDLE_VALUE) { do { wstring x = f.cFileName; if (x == L"." || x == L"..") continue; if (x.size() > 5 && !_wcsicmp(x.c_str() + x.size() - 5, L".vst3")) enc.push_back(d + L"\\" + x); else if ((f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !(f.dwFileAttributes & FILE_ATTRIBUTE_REPARSE_POINT) && n < 7 && x[0] != L'.' && !saltar(x)) sub.push_back(d + L"\\" + x); } while (FindNextFileW(q, &f)); FindClose(q); }
      l.lock(); for (auto &x : enc) ok.insert(x); for (auto &x : sub) cola.push_back({x, n + 1}); activos--; hay.notify_all(); } }
  void empezar() { cola.push_back({carpetaDe(FOLDERID_ProgramFiles).substr(0, 2), 0}); /* solo el disco donde Windows instala los programas */ unsigned k = std::thread::hardware_concurrency(); k = k < 4 ? 4 : k > 8 ? 8 : k; for (unsigned i = 0; i < k; i++) h.emplace_back([this] { hilo(); }); }
  bool sigue() { std::lock_guard<std::mutex> l(m); return !corta && !para && (activos || !cola.empty()); }
  std::set<wstring> van() { std::lock_guard<std::mutex> l(m); return ok; }
  ~Rastreo() { hay.notify_all(); for (auto &x : h) x.join(); }
};
static int contarVst2(const wstring &d, int hondo = 0) { int k = 0; WIN32_FIND_DATAW f; HANDLE h = FindFirstFileW((d + L"\\*").c_str(), &f); if (h == INVALID_HANDLE_VALUE) return 0; do { wstring n = f.cFileName; if (n == L"." || n == L"..") continue; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (hondo < 4) k += contarVst2(d + L"\\" + n, hondo + 1); } else if (n.size() > 4 && !_wcsicmp(n.c_str() + n.size() - 4, L".dll")) k++; } while (FindNextFileW(h, &f)); FindClose(h); return k; }
static wstring leer(const wstring &p) { FILE *f = nullptr; if (_wfopen_s(&f, p.c_str(), L"rb") || !f) return L""; std::string s; char b[4096]; size_t n; while ((n = fread(b, 1, sizeof b, f))) s.append(b, n); fclose(f); int k = MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), nullptr, 0); wstring w(k, 0); MultiByteToWideChar(CP_UTF8, 0, s.data(), (int)s.size(), &w[0], k); return w; }
static void escribir(const wstring &p, const wstring &w) { int k = WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), nullptr, 0, nullptr, nullptr); std::string s(k, 0); WideCharToMultiByte(CP_UTF8, 0, w.data(), (int)w.size(), &s[0], k, nullptr, nullptr); FILE *f = nullptr; if (!_wfopen_s(&f, p.c_str(), L"wb") && f) { fwrite(s.data(), 1, s.size(), f); fclose(f); } }
static wstring sello(const wstring &p) { WIN32_FILE_ATTRIBUTE_DATA a; if (!GetFileAttributesExW(p.c_str(), GetFileExInfoStandard, &a)) return L"0"; wchar_t b[64]; swprintf(b, 64, L"%08lx%08lx.%lu", a.ftLastWriteTime.dwHighDateTime, a.ftLastWriteTime.dwLowDateTime, a.nFileSizeLow); return b; }
static void aviso(const wstring &s) { { std::lock_guard<std::mutex> l(mb); avisos.push_back(s); } PostMessageW(win, WM_VST, 2, 0); }
// la lista guardada: por cada archivo una línea "A ruta sello" y debajo una "C ..." por plugin, o "X motivo"
typedef std::map<wstring, std::pair<wstring, wstring>> Vieja;
static Lin lineas(const wstring &s) { Lin l; size_t i = 0; while (i < s.size()) { size_t j = s.find(L'\n', i); if (j == wstring::npos) j = s.size(); if (j > i) l.push_back(s.substr(i, j - i)); i = j + 1; } return l; }
static wstring revisar(const wstring &p) {
  wstring r, sal = dat + L"\\revision.txt"; DeleteFileW(sal.c_str()); wstring l = L"\"" + prog + L"\\PulsoVST.exe\" --revisar \"" + p + L"\" \"" + sal + L"\""; STARTUPINFOW si{sizeof si}; PROCESS_INFORMATION pi{}; std::vector<wchar_t> b(l.begin(), l.end()); b.push_back(0);
  if (CreateProcessW(nullptr, b.data(), nullptr, nullptr, FALSE, BELOW_NORMAL_PRIORITY_CLASS, nullptr, nullptr, &si, &pi)) { DWORD w = WAIT_TIMEOUT; for (int t = 0; t < 600 && !corta && w == WAIT_TIMEOUT; t++) w = WaitForSingleObject(pi.hProcess, 100); if (w != WAIT_OBJECT_0) { TerminateProcess(pi.hProcess, 9); r = L"X\tNo respondió\n"; } else r = leer(sal); CloseHandle(pi.hProcess); CloseHandle(pi.hThread); }
  return r.empty() ? L"X\tSe cerró al abrirlo\n" : r;
}
// revisa solo lo nuevo o lo que cambió; con "otra" da una segunda oportunidad a los que fallaron
static wstring una; // con "probar otra vez": solo este archivo
static bool procesar(const std::set<wstring> &f, Vieja &v, bool otra, bool callado) {
  wstring nuevo; int n = 0; for (auto &p : f) { if (corta) return false; n++; wstring q = sello(p); auto z = v.find(p); if (z == v.end() || z->second.first != q || (otra && z->second.second[0] == L'X' && (una.empty() || una == p))) { aviso(L"v\tbusca\t" + std::to_wstring(n) + L"\t" + std::to_wstring(f.size()) + L"\t" + p); wstring r = revisar(p); if (corta) return false; v[p] = {q, r}; } nuevo += L"A\t" + p + L"\t" + q + L"\n" + v[p].second; }
  int k = 0; wstring c = carpetaDe(FOLDERID_ProgramFiles), m = carpetaDe(FOLDERID_ProgramFilesCommon); for (auto &d : {c + L"\\VSTPlugins", c + L"\\VstPlugins64", c + L"\\Steinberg\\VSTPlugins", m + L"\\VST2", m + L"\\Steinberg\\VST2"}) k += contarVst2(d); if (k) nuevo += L"V\t" + std::to_wstring(k) + L"\n";
  if (callado && nuevo == leer(dat + L"\\plugins.txt")) return true; escribir(dat + L"\\plugins.txt", nuevo); aviso(L"v\tlista\n" + nuevo); return true;
}
// modo -1: al volver a Pulso, en silencio; 0: normal; 2: todo el disco de programas. La primera vez siempre es así
static void buscar(int modo) {
  SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); wstring marca = dat + L"\\escaneo.txt"; if (GetFileAttributesW(marca.c_str()) == INVALID_FILE_ATTRIBUTES) modo = 2;
  Vieja v; wstring act; for (auto &l : lineas(leer(dat + L"\\plugins.txt"))) { if (!l.compare(0, 2, L"A\t")) { size_t t = l.find(L'\t', 2); act = l.substr(2, t - 2); v[act] = {l.substr(t + 1), L""}; } else if (l[0] != L'V' && !act.empty()) v[act].second += l + L"\n"; } for (auto i = v.begin(); i != v.end();) if (i->second.second.empty()) i = v.erase(i); else ++i;
  Lin car = lineas(leer(dat + L"\\carpetas.txt")); std::set<wstring> f; juntarArchivos(carpetaDe(FOLDERID_ProgramFilesCommon) + L"\\VST3", f); juntarArchivos(carpetaDe(FOLDERID_LocalAppData) + L"\\Programs\\Common\\VST3", f); for (auto &e : car) juntarArchivos(e, f);
  if (procesar(f, v, modo >= 2, modo < 0) && modo == 2) {
    Rastreo R; R.empezar(); auto nuevas = [&] { bool hay = false; for (auto &p : R.van()) if (!f.count(p)) { size_t k = p.rfind(L'\\'); if (k < 3) continue; wstring d = p.substr(0, k); if (std::find(car.begin(), car.end(), d) == car.end()) { car.push_back(d); escribir(dat + L"\\carpetas.txt", leer(dat + L"\\carpetas.txt") + d + L"\n"); } f.insert(p); hay = true; } if (hay) procesar(f, v, false, false); };
    while (R.sigue()) { Sleep(200); nuevas(); } nuevas(); if (!para && !corta) escribir(marca, L"1\n"); }
  para = false; una.clear(); aviso(L"v\tfin"); buscando = false;
}
void vst_iniciar(HWND w, const wstring &p, const wstring &d, void (*f)(const wstring &)) { win = w; prog = p; dat = d; pag = f; pu_vst({evento, tocar, juntar, efecto}); }
void vst_motor(double sr) { SRv = sr; }

static ULONGLONG ultima = 0;
static void busca(int modo) { if (buscando.exchange(true)) return; if (hb.joinable()) hb.join(); ultima = GetTickCount64(); hb = std::thread(buscar, modo); }
void vst_volver() { if (ultima && GetTickCount64() - ultima > 10000) busca(-1); } // quizá instaló un plugin mientras tanto
static void carpeta() {
  IFileOpenDialog *d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) return; DWORD o; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM); d->SetTitle(L"Carpeta con plugins VST3");
  IShellItem *i = nullptr; if (SUCCEEDED(d->Show(win)) && SUCCEEDED(d->GetResult(&i))) { PWSTR p = nullptr; if (SUCCEEDED(i->GetDisplayName(SIGDN_FILESYSPATH, &p))) { wstring s = leer(dat + L"\\carpetas.txt"); if ((L"\n" + s).find(L"\n" + wstring(p) + L"\n") == wstring::npos) escribir(dat + L"\\carpetas.txt", s + p + L"\n"); CoTaskMemFree(p); busca(0); } i->Release(); } d->Release();
}
static wstring tap; // ventanas de Pulso que van delante de las de plugins
static wstring tec; // teclas de la PC que tocan notas: valen también con la ventana de un plugin al frente
void vst_pagina(const wstring &s) {
  Lin a = partir(s.substr(2)); const wstring k = a[0]; if (k == L"buscar") return busca(a.size() > 1 ? _wtoi(a[1].c_str()) : 0); if (k == L"para") { para = true; return; } if (k == L"carpeta") return carpeta();
  if (k == L"teclas") { tec = s.substr(2); for (auto &c : casas) mandar(c.second, tec); return; }
  if (k == L"tapas") { tap = s.substr(2); for (auto &c : casas) mandar(c.second, tap); return; }
  if (a.size() < 2) return; if (k == L"probar") { if (!buscando) { una = a[1]; busca(3); } return; } if (k == L"abrir" && a.size() > 3) return abrir(a); int i = _wtoi(a[1].c_str()); if (k == L"cerrar") return quitar(i);
  Inst *I = i < 0 || i >= VMAX ? nullptr : ins[i].load(); if (!I) return; if (k == L"fuera") { I->c->fuera = a.size() > 2 && a[2] == L"1"; return; } // exportando: se espera al plugin lo que haga falta
  auto c = casas.find(I->ruta); if (c != casas.end()) mandar(c->second, s.substr(2)); // ventana, estado, lista, control
}
void vst_proceso(const COPYDATASTRUCT *c) {
  if (c->cbData < 4 || c->cbData > 1u << 28) return; wstring s((const wchar_t *)c->lpData, c->cbData / 2 - 1); if (s.compare(0, 5, L"hola\t")) { pag(L"v\t" + s); return; }
  Lin a = partir(s, 3); if (a.size() < 3) return; auto k = casas.find(a[2]); if (k == casas.end()) return; k->second.w = (HWND)(UINT_PTR)_wcstoui64(a[1].c_str(), nullptr, 10); auto q = std::move(k->second.cola); k->second.cola.clear(); for (auto &x : q) mandar(k->second, x); if (!tec.empty()) mandar(k->second, tec); if (!tap.empty()) mandar(k->second, tap);
}
void vst_aviso(WPARAM w, LPARAM l) {
  if (w == 7) { pag(L"v\ttecla\t" + std::to_wstring(l & 0x1FF) + L"\t" + (l & 0x10000 ? L"1" : L"0")); return; }
  if (w == 2) { std::vector<wstring> v; { std::lock_guard<std::mutex> z(mb); v.swap(avisos); } for (auto &s : v) { if (!s.compare(0, 8, L"v\tlista\n")) { sabidas.clear(); for (size_t i = 0; (i = s.find(L"\nA\t", i)) != wstring::npos;) { i += 3; sabidas.insert(s.substr(i, s.find(L'\t', i) - i)); } } pag(s); } return; }
  for (auto it = casas.begin(); it != casas.end(); ++it) if (it->second.pid == (DWORD)l) { wstring r = it->first; UnregisterWait(it->second.espera); CloseHandle(it->second.proc); casas.erase(it); for (int i = 0; i < VMAX; i++) { Inst *I = ins[i].load(); if (I && I->ruta == r) { I->muerto = true; pag(L"v\tcayo\t" + std::to_wstring(i)); } } return; }
}
void vst_reinicio() { for (int i = 0; i < VMAX; i++) quitar(i); }
void vst_frente(bool f) { for (auto &k : casas) if (k.second.w) PostMessageW(k.second.w, WM_VST, f, 0); }
void vst_procesos(std::vector<Proceso> &l) { for (auto &k : casas) { std::wstring n = k.first.substr(k.first.find_last_of(L'\\') + 1); if (n.size() > 5) n.resize(n.size() - 5); l.push_back({k.second.pid, L"V", n}); } }
bool vst_mio(DWORD h) { HANDLE t = OpenThread(THREAD_QUERY_LIMITED_INFORMATION, FALSE, h); if (!t) return false; DWORD p = GetProcessIdOfThread(t); CloseHandle(t); for (auto &k : casas) if (k.second.pid == p) return true; return false; }
void vst_cerrar() { corta = true; para = true; if (hb.joinable()) hb.join(); for (auto &k : casas) { if (k.second.espera) UnregisterWait(k.second.espera); if (k.second.w) PostMessageW(k.second.w, WM_CLOSE, 0, 0); else TerminateProcess(k.second.proc, 0); } }
void vst_matar() { for (auto &k : casas) TerminateProcess(k.second.proc, 7); } // solo para las pruebas
