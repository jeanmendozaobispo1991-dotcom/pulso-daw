// Carpetas de samples: Pulso guarda la lista, lee los nombres en segundo plano y la pantalla abre cada audio cuando se usa.
#include "muestras.h"
#include <shlobj.h>
#include <shlwapi.h>
#include <cstdio>
#include <mutex>
#include <thread>
#include <vector>
using std::wstring;
struct Raiz { int id; wstring ruta; };
static std::vector<Raiz> rs; static int sig = 1; static HWND win; static wstring lista; static void (*pag)(const wstring &); static std::mutex mx; static std::vector<std::pair<int, wstring>> hechas;
static void avisar(int id, wstring &&t) { { std::lock_guard<std::mutex> l(mx); hechas.emplace_back(id, std::move(t)); } PostMessageW(win, WM_MUES, 2, 0); }
static wstring largo(const wstring &p) { return p.compare(0, 2, L"\\\\") ? L"\\\\?\\" + p : p; }
static wstring nombre(const wstring &p) { size_t i = p.find_last_of(L'\\'); return i == wstring::npos || i + 1 >= p.size() ? p : p.substr(i + 1); }
static void guardar() { FILE *f = nullptr; if (_wfopen_s(&f, lista.c_str(), L"wb") || !f) return; for (auto &r : rs) { fwrite(r.ruta.data(), 2, r.ruta.size(), f); fwrite(L"\n", 2, 1, f); } fclose(f); }
static bool audio(const wchar_t *n) { const wchar_t *e = PathFindExtensionW(n); for (const wchar_t *x : {L".wav", L".mp3", L".flac", L".ogg", L".aif", L".aiff", L".m4a"}) if (!_wcsicmp(e, x)) return true; return false; }
// La primera lectura va mostrando lo que encuentra cada cuarto de segundo. Lo leído se guarda: al abrir Pulso la lista aparece sin esperar al disco
struct Parte { int id; wstring cab; size_t ya; ULONGLONG t; };
static void parte(Parte &p, const wstring &o) { if (o.size() > p.ya) avisar(p.id, L"s\tparte\t" + p.cab + L"\t1" + o.substr(p.ya)); p.ya = o.size(); p.t = GetTickCount64(); }
static wstring memoria(const wstring &ruta) { unsigned long long h = 1469598103934665603ull; for (wchar_t c : ruta) h = (h ^ towlower(c)) * 1099511628211ull; wchar_t b[40]; swprintf_s(b, L".%016llx.txt", h); return lista + b; }
static wstring recordar(const wstring &f) { wstring r; HANDLE h = CreateFileW(f.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return r; LARGE_INTEGER z; DWORD k = 0; if (GetFileSizeEx(h, &z) && z.QuadPart > 0 && z.QuadPart < 64000000 && !(z.QuadPart & 1)) { r.resize((size_t)z.QuadPart / 2); if (!ReadFile(h, &r[0], (DWORD)z.QuadPart, &k, nullptr) || k != z.QuadPart) r.clear(); } CloseHandle(h); return r.compare(0, 3, L"\nD\t") ? L"" : r; }
static void anotar(const wstring &f, const wstring &o) { wstring t = f + L".tmp"; HANDLE h = CreateFileW(t.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr); if (h == INVALID_HANDLE_VALUE) return; DWORD k = 0; bool ok = WriteFile(h, o.data(), (DWORD)(o.size() * 2), &k, nullptr) && k == o.size() * 2; CloseHandle(h); if (!ok || !MoveFileExW(t.c_str(), f.c_str(), MOVEFILE_REPLACE_EXISTING)) DeleteFileW(t.c_str()); }
static void leer(const wstring &base, const wstring &rel, wstring &o, int &n, int hondo, Parte *p) {
  WIN32_FIND_DATAW f; HANDLE h = FindFirstFileExW((largo(base) + (rel.empty() ? L"" : L"\\" + rel) + L"\\*").c_str(), FindExInfoBasic, &f, FindExSearchNameMatch, nullptr, FIND_FIRST_EX_LARGE_FETCH); if (h == INVALID_HANDLE_VALUE) return; std::vector<wstring> sub; bool cab = false;
  do { if (f.cFileName[0] == L'.' || !wcscmp(f.cFileName, L"__MACOSX")) continue; if (f.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) { if (!(f.dwFileAttributes & (FILE_ATTRIBUTE_REPARSE_POINT | FILE_ATTRIBUTE_SYSTEM)) && hondo < 12) sub.push_back(f.cFileName); } else if (audio(f.cFileName) && n < 60000) { if (!cab) { o += L"\nD\t" + rel; cab = true; } o += L"\nF\t"; o += f.cFileName; n++; } } while (FindNextFileW(h, &f)); FindClose(h); if (p && GetTickCount64() - p->t > 250) parte(*p, o);
  for (auto &s : sub) if (n < 60000) leer(base, rel.empty() ? s : rel + L"\\" + s, o, n, hondo + 1, p);
}
static void revisar(const Raiz &r) { std::thread([r] { SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_BELOW_NORMAL); wstring cab = std::to_wstring(r.id) + L"\t" + nombre(r.ruta) + L"\t" + r.ruta, f = memoria(r.ruta), v = recordar(f), o; int n = 0; if (!v.empty()) avisar(r.id, L"s\tlista\t" + cab + L"\t1" + v);
  if (GetFileAttributesW(largo(r.ruta).c_str()) == INVALID_FILE_ATTRIBUTES) return avisar(r.id, L"s\tlista\t" + cab + L"\t0"); Parte p{r.id, cab, 0, GetTickCount64() - 150}; leer(r.ruta, L"", o, n, 0, v.empty() ? &p : nullptr); if (o == v && !v.empty()) return; if (v.empty() && p.ya) { parte(p, o); avisar(r.id, L"s\tfin\t" + cab + L"\t1"); } else avisar(r.id, L"s\tlista\t" + cab + L"\t1" + o); if (o.empty()) DeleteFileW(f.c_str()); else anotar(f, o); }).detach(); }
// https://muestrasN.example/ruta -> archivo de audio dentro de esa carpeta, y nada más
wstring muestras_archivo(const wchar_t *u) {
  if (wcsncmp(u, L"https://muestras", 16)) return L""; wchar_t *f; int id = (int)wcstol(u + 16, &f, 10); if (wcsncmp(f, L".example/", 9)) return L"";
  wstring p = f + 9; DWORD n = (DWORD)p.size() + 1; p.resize(n); if (FAILED(UrlUnescapeW(&p[0], nullptr, &n, URL_UNESCAPE_INPLACE | URL_UNESCAPE_AS_UTF8))) return L""; p.resize(wcslen(p.c_str())); for (auto &c : p) if (c == L'/') c = L'\\';
  if (p.empty() || (L"\\" + p + L"\\").find(L"\\..\\") != wstring::npos || p.find(L':') != wstring::npos || !audio(p.c_str())) return L"";
  for (auto &r : rs) if (r.id == id) { wstring t = r.ruta + (r.ruta.back() == L'\\' ? L"" : L"\\") + p; return t.size() < 250 ? t : largo(t); } return L"";
}
void muestras_agregar(const wstring &p0) {
  wstring p = p0; while (p.size() > 3 && p.back() == L'\\') p.pop_back(); DWORD a = GetFileAttributesW(largo(p).c_str()); if (a == INVALID_FILE_ATTRIBUTES || !(a & FILE_ATTRIBUTE_DIRECTORY)) return; for (auto &r : rs) if (!_wcsicmp(r.ruta.c_str(), p.c_str())) { pag(L"s\tya\t" + nombre(p)); return revisar(r); }
  rs.push_back({sig++, p}); guardar(); pag(L"s\tnueva\t" + std::to_wstring(rs.back().id) + L"\t" + nombre(p)); revisar(rs.back());
}
void muestras_preparar(HWND v, const wstring &d, void (*p)(const wstring &)) {
  win = v; pag = p; lista = d + L"\\samples.txt"; FILE *f = nullptr; if (_wfopen_s(&f, lista.c_str(), L"rb") || !f) return; wstring s; wchar_t b[4096]; size_t k; while ((k = fread(b, 2, 4096, f)) > 0) s.append(b, k); fclose(f); size_t i = 0, j; while ((j = s.find(L'\n', i)) != wstring::npos) { if (j > i) rs.push_back({sig++, s.substr(i, j - i)}); i = j + 1; }
}
void muestras_orden(const wstring &o) {
  if (o == L"inicio") { for (auto &r : rs) revisar(r); } else if (o == L"carpeta") PostMessageW(win, WM_MUES, 1, 0); // la ventana de Windows se abre fuera del aviso de la pantalla: dentro se quedaría trabada
  else if (!o.compare(0, 7, L"quitar\t")) { int id = _wtoi(o.c_str() + 7); for (size_t i = 0; i < rs.size(); i++) if (rs[i].id == id) { DeleteFileW(memoria(rs[i].ruta).c_str()); rs.erase(rs.begin() + i); guardar(); break; } }
}
void muestras_aviso(WPARAM k) {
  if (k == 2) { std::vector<std::pair<int, wstring>> h; { std::lock_guard<std::mutex> l(mx); h.swap(hechas); } for (auto &s : h) for (auto &r : rs) if (r.id == s.first) { pag(s.second); break; } return; }
  IFileOpenDialog *d = nullptr; if (FAILED(CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_ALL, IID_PPV_ARGS(&d)))) { pag(L"s\terror"); return; } DWORD o; d->GetOptions(&o); d->SetOptions(o | FOS_PICKFOLDERS | FOS_FORCEFILESYSTEM | FOS_ALLOWMULTISELECT); d->SetTitle(L"Elige tu carpeta de samples"); d->SetOkButtonLabel(L"Agregar carpeta");
  IShellItemArray *a = nullptr; if (SUCCEEDED(d->Show(win)) && SUCCEEDED(d->GetResults(&a))) { DWORD n = 0; a->GetCount(&n); for (DWORD i = 0; i < n; i++) { IShellItem *t = nullptr; PWSTR p = nullptr; if (SUCCEEDED(a->GetItemAt(i, &t))) { if (SUCCEEDED(t->GetDisplayName(SIGDN_FILESYSPATH, &p))) { muestras_agregar(p); CoTaskMemFree(p); } t->Release(); } } a->Release(); } d->Release();
}
