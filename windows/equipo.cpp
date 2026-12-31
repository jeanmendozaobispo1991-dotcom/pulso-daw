// Equipos MIDI (los que Windows muestra, incluidos los puertos de una interfaz) y consumo de Pulso.
#include "equipo.h"
#include "audio.h"
#include <mmsystem.h>
#include <psapi.h>
#include <atomic>
#include <map>
#include <mutex>
using std::wstring;
struct Midi { wstring nombre; HMIDIIN h = nullptr; int estado = 0; bool visto = false; }; // estado: 0 apagado, 1 abierto, 2 lo usa otro programa
struct Ev { int d; DWORD m; double t; };
static std::map<int, Midi> eq; static int sig = 1; static std::vector<wstring> apagados; static bool pedido = false; static HWND win; static void (*pag)(const wstring &);
static std::mutex mx; static std::vector<Ev> cola; static std::atomic<bool> puesto{false};

static void CALLBACK llega(HMIDIIN, UINT m, DWORD_PTR d, DWORD_PTR a, DWORD_PTR) { // hilo de Windows: se anota la hora y se pasa a la ventana
  if (m != MIM_DATA || (a & 0xFF) >= 0xF0) return; { std::lock_guard<std::mutex> l(mx); if (cola.size() < 4096) cola.push_back({(int)d, (DWORD)a, audio_hora()}); } if (!puesto.exchange(true)) PostMessageW(win, WM_MIDI, 0, 0);
}
void midi_mensajes() { puesto = false; std::vector<Ev> c; { std::lock_guard<std::mutex> l(mx); c.swap(cola); } if (c.empty()) return; wstring t = L"m\te"; wchar_t b[80]; for (auto &e : c) { swprintf(b, 80, L"\n%d\t%lu\t%lu\t%lu\t%.6f", e.d, (unsigned long)(e.m & 255), (unsigned long)(e.m >> 8 & 127), (unsigned long)(e.m >> 16 & 127), e.t); t += b; } pag(t); }
static void cerrar(Midi &m) { if (m.h) { midiInStop(m.h); midiInReset(m.h); midiInClose(m.h); m.h = nullptr; } }
void midi_revisar() { // encuentra los equipos nuevos y suelta los que ya no están; se llama cuando Windows avisa un cambio
  if (!pedido) return; for (auto &q : eq) q.second.visto = false; const UINT n = midiInGetNumDevs(); std::map<wstring, int> rep; std::vector<std::pair<int, UINT>> abrir;
  for (UINT i = 0; i < n; i++) { MIDIINCAPSW c; if (midiInGetDevCapsW(i, &c, sizeof c)) continue; wstring s = c.szPname; for (auto &x : s) if (x < 32) x = 32; if (int k = ++rep[s]; k > 1) s += L" (" + std::to_wstring(k) + L")"; int id = 0; for (auto &q : eq) if (q.second.nombre == s) id = q.first; if (!id) { id = sig++; eq[id].nombre = s; } eq[id].visto = true; abrir.push_back({id, i}); }
  for (auto it = eq.begin(); it != eq.end();) if (!it->second.visto) { cerrar(it->second); it = eq.erase(it); } else ++it;
  for (auto &p : abrir) { Midi &m = eq[p.first]; bool no = false; for (auto &a : apagados) no = no || a == m.nombre; if (no) { cerrar(m); m.estado = 0; } else if (!m.h) { if (midiInOpen(&m.h, p.second, (DWORD_PTR)llega, (DWORD_PTR)p.first, CALLBACK_FUNCTION) == MMSYSERR_NOERROR) { midiInStart(m.h); m.estado = 1; } else { m.h = nullptr; m.estado = 2; } } }
  wstring t = L"m\tlista"; for (auto &q : eq) t += L"\n" + std::to_wstring(q.first) + L"\t" + std::to_wstring(q.second.estado) + L"\t" + q.second.nombre; pag(t);
}
void midi_preparar(HWND v, void (*p)(const wstring &)) { win = v; pag = p; }
void midi_orden(const wstring &o) { // "lista" y los nombres de los equipos apagados
  if (o.compare(0, 5, L"lista")) return; apagados.clear(); size_t a = o.find(L'\t'); while (a != wstring::npos) { size_t b = o.find(L'\t', a + 1); wstring s = o.substr(a + 1, b == wstring::npos ? b : b - a - 1); if (!s.empty()) apagados.push_back(s); a = b; } pedido = true; midi_revisar();
}
void midi_cerrar() { for (auto &q : eq) cerrar(q.second); eq.clear(); }

// uso de procesador entre dos preguntas y memoria propia de cada proceso
// memoria que de verdad ocupa en la RAM y no comparte con otros: el mismo número que muestra el Administrador de tareas
struct Memo { PROCESS_MEMORY_COUNTERS_EX b; SIZE_T priv; ULONG64 com; };
static double ram(HANDLE h, double &res) { Memo m = {}; m.b.cb = sizeof m; if (GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS *)&m, sizeof m) && m.priv) { res = m.b.PrivateUsage / 1048576.; return m.priv / 1048576.; } m = {}; GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS *)&m.b, sizeof m.b); res = m.b.PrivateUsage / 1048576.; return (m.b.WorkingSetSize < m.b.PrivateUsage ? m.b.WorkingSetSize : m.b.PrivateUsage) / 1048576.; }
struct Uso { ULONGLONG cpu, t; };
std::wstring consumo(const std::vector<Proceso> &l) {
  static std::map<DWORD, Uso> an; std::map<DWORD, Uso> nu; static const DWORD nc = [] { SYSTEM_INFO s; GetSystemInfo(&s); return s.dwNumberOfProcessors ? s.dwNumberOfProcessors : 1; }(); wstring t = L"c"; wchar_t b[80];
  for (auto &p : l) { HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, p.pid); if (!h) continue; double res = 0, me = ram(h, res); FILETIME a, z, k, u, y; ULONGLONG c = 0; if (GetProcessTimes(h, &a, &z, &k, &u)) c = ((ULONGLONG)k.dwHighDateTime << 32 | k.dwLowDateTime) + ((ULONGLONG)u.dwHighDateTime << 32 | u.dwLowDateTime);
    GetSystemTimeAsFileTime(&y); ULONGLONG q = (ULONGLONG)y.dwHighDateTime << 32 | y.dwLowDateTime; double pc = 0; auto i = an.find(p.pid); if (i != an.end() && q > i->second.t && c >= i->second.cpu) pc = (c - i->second.cpu) * 100. / (q - i->second.t) / nc; nu[p.pid] = {c, q}; CloseHandle(h);
    swprintf(b, 80, L"\t%.2f\t%.1f\t", pc, me); t += L"\n" + p.tipo + b + p.nombre; swprintf(b, 80, L"\t%.1f", res); t += b; }
  an.swap(nu); return t;
}
