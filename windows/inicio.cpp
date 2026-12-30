#include "inicio.h"
#include <wincodec.h>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <mutex>
#include <string>
#include <vector>
// Corre en su propio hilo para verse al instante. Solo dibuja mientras la barra avanza.
static HANDLE hilo; static std::atomic<HWND> vent{nullptr}; static std::atomic<int> meta{8}; static std::mutex mt; static std::wstring txt = L"Abriendo Pulso…"; static HINSTANCE hin; static bool cierra = false; static int alfa = 255;
static int W, H, bx, by, bw, bh; static double esc = 1, va = 0; static HBITMAP dib; static HDC mem; static DWORD *px; static std::vector<DWORD> logo;

static bool cargar(double e) { // el logo viene dentro del programa
  HRSRC r = FindResourceW(hin, MAKEINTRESOURCEW(2), (LPCWSTR)RT_RCDATA); HGLOBAL g = r ? LoadResource(hin, r) : nullptr; if (!g) return false; IWICImagingFactory *f = nullptr; if (FAILED(CoCreateInstance(CLSID_WICImagingFactory, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&f)))) return false;
  IWICStream *s = nullptr; IWICBitmapDecoder *d = nullptr; IWICBitmapFrameDecode *c = nullptr; IWICFormatConverter *v = nullptr; IWICBitmapScaler *z = nullptr; bool ok = false; UINT w = 0, h = 0;
  if (SUCCEEDED(f->CreateStream(&s)) && SUCCEEDED(s->InitializeFromMemory((BYTE *)LockResource(g), SizeofResource(hin, r))) && SUCCEEDED(f->CreateDecoderFromStream(s, nullptr, WICDecodeMetadataCacheOnLoad, &d)) && SUCCEEDED(d->GetFrame(0, &c)) && SUCCEEDED(f->CreateFormatConverter(&v)) && SUCCEEDED(v->Initialize(c, GUID_WICPixelFormat32bppPBGRA, WICBitmapDitherTypeNone, nullptr, 0, WICBitmapPaletteTypeCustom)) && SUCCEEDED(v->GetSize(&w, &h)) && SUCCEEDED(f->CreateBitmapScaler(&z))) {
    W = (int)(w * e / 2); H = (int)(h * e / 2); logo.resize((size_t)W * H); ok = SUCCEEDED(z->Initialize(v, W, H, WICBitmapInterpolationModeFant)) && SUCCEEDED(z->CopyPixels(nullptr, W * 4, W * H * 4, (BYTE *)logo.data())); }
  for (IUnknown *u : {(IUnknown *)z, (IUnknown *)v, (IUnknown *)c, (IUnknown *)d, (IUnknown *)s, (IUnknown *)f}) if (u) u->Release(); return ok;
}
static void mezcla(DWORD &d, int r, int g, int b, double a) { double k = 1 - a; int A = (int)((d >> 24) * k + 255 * a), R = (int)((d >> 16 & 255) * k + r * a), G = (int)((d >> 8 & 255) * k + g * a), B = (int)((d & 255) * k + b * a); d = (DWORD)A << 24 | R << 16 | G << 8 | B; }
static double borde(double x, double y, double w, double h) { double r = h / 2, cx = x < r ? r : x > w - r ? w - r : x, q = r - hypot(x - cx, y - r) + .5; return q < 0 ? 0 : q > 1 ? 1 : q; }
static void texto(const std::wstring &t, int y0, int h) { // letras blancas con sombra: se dibujan aparte y su brillo hace de transparencia
  BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -h, 1, 32, BI_RGB}; DWORD *p = nullptr; HDC m = CreateCompatibleDC(nullptr); HBITMAP b = CreateDIBSection(m, &bi, DIB_RGB_COLORS, (void **)&p, nullptr, 0); if (!b) { DeleteDC(m); return; } HGDIOBJ o = SelectObject(m, b); HFONT f = CreateFontW(-(int)(14.5 * esc), 0, 0, 0, FW_NORMAL, 0, 0, 0, DEFAULT_CHARSET, 0, 0, ANTIALIASED_QUALITY, 0, L"Segoe UI"); HGDIOBJ of = SelectObject(m, f);
  SetBkMode(m, TRANSPARENT); SetTextColor(m, RGB(255, 255, 255)); RECT r{0, 0, W, h}; DrawTextW(m, t.c_str(), -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX); GdiFlush(); int k = (int)(esc + .5); if (k < 1) k = 1;
  for (int y = 0; y < h; y++) for (int x = 0; x < W; x++) { if (y0 + y >= H) break; int s = 0; for (int dy = -1; dy <= 2; dy++) for (int dx = -1; dx <= 1; dx++) { int Y = y - dy * k, X = x - dx * k; if (Y >= 0 && Y < h && X >= 0 && X < W) s += p[Y * W + X] & 255; } DWORD &d = px[(y0 + y) * W + x]; if (s) mezcla(d, 0, 0, 0, (std::min)(.75, s / 255. * .16)); if (int a = p[y * W + x] & 255) mezcla(d, 255, 255, 255, a / 255.); }
  SelectObject(m, of); SelectObject(m, o); DeleteObject(f); DeleteObject(b); DeleteDC(m);
}
static void pintar(HWND h) {
  memcpy(px, logo.data(), logo.size() * 4); for (int y = 0; y < bh; y++) for (int x = 0; x < bw; x++) { double a = borde(x + .5, y + .5, bw, bh); DWORD &d = px[(by + y) * W + bx + x]; mezcla(d, 0, 0, 0, a * .5); double n = bw * va / 100; if (x < n) { double t = (double)x / bw, u = t < .45 ? t / .45 : (t - .45) / .55; int A[3] = {47, 217, 251}, B[3] = {63, 125, 255}, C[3] = {164, 45, 245}, *p = t < .45 ? A : B, *q = t < .45 ? B : C; mezcla(d, (int)(p[0] + (q[0] - p[0]) * u), (int)(p[1] + (q[1] - p[1]) * u), (int)(p[2] + (q[2] - p[2]) * u), borde(x + .5, y + .5, n < bh ? bh : n, bh)); } }
  std::wstring t; { std::lock_guard<std::mutex> l(mt); t = txt; } texto(t, by + bh + (int)(8 * esc), (int)(26 * esc)); BLENDFUNCTION f{AC_SRC_OVER, 0, (BYTE)alfa, AC_SRC_ALPHA}; POINT o{0, 0}; SIZE z{W, H}; UpdateLayeredWindow(h, nullptr, nullptr, &z, mem, &o, 0, &f, ULW_ALPHA);
}
static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  if (m == WM_APP) { if (w) cierra = true; SetTimer(h, 1, 16, nullptr); return 0; }
  if (m == WM_TIMER) { double t = cierra ? 100 : meta.load(); va += (t - va) * (cierra ? .4 : .16); if (fabs(t - va) < .3) va = t; if (cierra && va > 97) alfa -= 34; if (alfa <= 0) { KillTimer(h, 1); DestroyWindow(h); return 0; } pintar(h); if (va == t && !cierra) KillTimer(h, 1); return 0; }
  if (m == WM_DESTROY) { PostQuitMessage(0); return 0; } if (m == WM_CLOSE) return 0; return DefWindowProcW(h, m, w, l);
}
static DWORD WINAPI corre(LPVOID) {
  CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED); POINT c; GetCursorPos(&c); HMONITOR mo = MonitorFromPoint(c, MONITOR_DEFAULTTOPRIMARY); MONITORINFO mi{sizeof mi}; GetMonitorInfoW(mo, &mi); WNDCLASSW k{}; k.lpfnWndProc = proc; k.hInstance = hin; k.lpszClassName = L"PulsoInicio"; k.hCursor = LoadCursor(nullptr, IDC_ARROW); k.hIcon = LoadIconW(hin, MAKEINTRESOURCEW(1)); RegisterClassW(&k);
  HWND h = CreateWindowExW(WS_EX_LAYERED | WS_EX_APPWINDOW, L"PulsoInicio", L"Pulso", WS_POPUP, mi.rcWork.left, mi.rcWork.top, 10, 10, nullptr, nullptr, hin, nullptr); esc = GetDpiForWindow(h) / 96.0;
  if (h && cargar(esc)) { BITMAPINFO bi{}; bi.bmiHeader = {sizeof(BITMAPINFOHEADER), W, -(H + (int)(30 * esc)), 1, 32, BI_RGB}; H += (int)(30 * esc); logo.resize((size_t)W * H); mem = CreateCompatibleDC(nullptr); dib = CreateDIBSection(mem, &bi, DIB_RGB_COLORS, (void **)&px, nullptr, 0); if (dib) { SelectObject(mem, dib); bw = (int)(220 * esc); bh = (int)(4 * esc); if (bh < 3) bh = 3; bx = (W - bw) / 2; by = H - (int)(56 * esc);
      SetWindowPos(h, nullptr, (mi.rcWork.left + mi.rcWork.right - W) / 2, (mi.rcWork.top + mi.rcWork.bottom - H) / 2, W, H, SWP_NOZORDER | SWP_NOACTIVATE); pintar(h); ShowWindow(h, SW_SHOW); vent = h; PostMessageW(h, WM_APP, 0, 0); MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } vent = nullptr; DeleteObject(dib); } DeleteDC(mem); }
  else if (h) DestroyWindow(h);
  logo.clear(); logo.shrink_to_fit(); CoUninitialize(); return 0;
}
void inicio_abrir(HINSTANCE h) { hin = h; hilo = CreateThread(nullptr, 0, corre, nullptr, 0, nullptr); }
void inicio_avance(int p, const wchar_t *t) { { std::lock_guard<std::mutex> l(mt); txt = t; } if (p > meta) meta = p; if (HWND h = vent) PostMessageW(h, WM_APP, 0, 0); }
void inicio_cerrar() { if (!hilo) return; for (int i = 0; i < 40 && !vent && WaitForSingleObject(hilo, 0) == WAIT_TIMEOUT; i++) Sleep(5); if (HWND h = vent) PostMessageW(h, WM_APP, 1, 0); CloseHandle(hilo); hilo = nullptr; }
