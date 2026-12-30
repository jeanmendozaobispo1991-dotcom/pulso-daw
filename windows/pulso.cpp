// Pulso para Windows: una ventana con la misma interfaz y el mismo motor que en Android.
// Los archivos viven en la carpeta "web" junto al programa. No abre ninguna página de internet.
#define UNICODE
#define _UNICODE
#include <windows.h>
#include <shlobj.h>
#include <shellapi.h>
#include <shlwapi.h>
#include <dwmapi.h>
#include <wrl.h>
#include <string>
#include "WebView2.h"
#include "audio.h"
#include "puente.h"
#include "vstmotor.h"
#include <fstream>
#include <sstream>
using namespace Microsoft::WRL; using std::wstring;

static const wchar_t *CLS = L"PulsoVentana", *KEY = L"Software\\Pulso", *HOST = L"https://pulso.example/index.html";
static ComPtr<ICoreWebView2Controller> ctl; static ComPtr<ICoreWebView2> web;
static wstring dirApp, dirDatos, pendiente, prueba; static bool listo = false, sinMotor = false, rapido = false, pruebaVst = false; static HWND win;
static ComPtr<ICoreWebView2Environment> amb; static ComPtr<ICoreWebView2SharedBuffer> mem; // memoria que comparten la pantalla y el motor nativo

static wstring carpeta(REFKNOWNFOLDERID id) { PWSTR p = nullptr; wstring r; if (SUCCEEDED(SHGetKnownFolderPath(id, 0, nullptr, &p))) r = p; CoTaskMemFree(p); return r; }

// abrir un .pulso: se copia a una carpeta propia y la interfaz lo lee desde ahí
static void abrir(const wstring &ruta) {
  if (ruta.empty()) return; if (!listo) { pendiente = ruta; return; }
  wstring d = dirDatos + L"\\entrada\\p.pulso"; if (!CopyFileW(ruta.c_str(), d.c_str(), FALSE)) return; SetFileAttributesW(d.c_str(), FILE_ATTRIBUTE_NORMAL);
  wstring js = L"fetch('https://entrada.example/p.pulso?'+Date.now()).then(r=>r.blob()).then(b=>prjAbrir(b))"; web->ExecuteScript(js.c_str(), nullptr);
}
static void medir() { if (!ctl) return; RECT r; GetClientRect(win, &r); ctl->put_Bounds(r);
  // en pantallas chicas o con escala de 125-150 %, la interfaz se achica lo justo para que entre completa
  double d = GetDpiForWindow(win) / 96.0, w = (r.right - r.left) / d, h = (r.bottom - r.top) / d; if (w < 50 || h < 50) return;
  double z = min(1.0, min(w / 1180, h / 660)); ctl->put_ZoomFactor(max(.6, z)); }
static void guardarVentana() { WINDOWPLACEMENT w{sizeof w}; if (GetWindowPlacement(win, &w)) RegSetKeyValueW(HKEY_CURRENT_USER, KEY, L"ventana", REG_BINARY, &w, sizeof w); }

static LRESULT CALLBACK proc(HWND h, UINT m, WPARAM w, LPARAM l) {
  switch (m) {
    case WM_SIZE: if (ctl) { ctl->put_IsVisible(w != SIZE_MINIMIZED); medir(); } return 0;
    case WM_MOVE: if (ctl) ctl->NotifyParentWindowPositionChanged(); return 0;
    case WM_DISPLAYCHANGE: medir(); return 0;
    case WM_SETFOCUS: if (ctl) ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); return 0;
    case WM_GETMINMAXINFO: ((MINMAXINFO *)l)->ptMinTrackSize = {900, 600}; return 0;
    case WM_DPICHANGED: { RECT *r = (RECT *)l; SetWindowPos(h, nullptr, r->left, r->top, r->right - r->left, r->bottom - r->top, SWP_NOZORDER | SWP_NOACTIVATE); return 0; }
    case WM_COPYDATA: { auto c = (COPYDATASTRUCT *)l; if (c->dwData == 3) { vst_proceso(c); return TRUE; } if (c->dwData == 1 && c->cbData >= 2 && c->cbData < 65536) { wstring s((wchar_t *)c->lpData, c->cbData / 2); while (!s.empty() && !s.back()) s.pop_back(); if (PathFileExistsW(s.c_str())) abrir(s); } return TRUE; }
    case WM_VST: if (w == 3) { if (GetForegroundWindow() != h) vst_frente(l != 0); } else vst_aviso(w, l); return 0;
    case WM_ACTIVATEAPP: if (w) vst_volver(); vst_frente(w || vst_mio((DWORD)l)); break; // las ventanas de plugins quedan delante solo mientras se usa Pulso
    case WM_ERASEBKGND: { RECT r; GetClientRect(h, &r); static HBRUSH b = CreateSolidBrush(RGB(18, 16, 18)); FillRect((HDC)w, &r, b); return 1; }
    case WM_CLOSE: guardarVentana(); if (web) { web->ExecuteScript(L"window.pcCerrar&&pcCerrar()", nullptr); SetTimer(h, 9, 350, nullptr); ShowWindow(h, SW_HIDE); return 0; } DestroyWindow(h); return 0;
    case WM_TIMER:
      if (w == 6) { KillTimer(h, 6); wstring p = pendiente; pendiente.clear(); abrir(p); }
      if (w == 5) { // prueba: Ctrl + rueda de verdad, con el mouse sobre la playlist
        KillTimer(h, 5); audio_informe(); SetForegroundWindow(h); RECT r; GetWindowRect(h, &r); SetCursorPos((r.left + r.right) / 2, r.top + (r.bottom - r.top) * 4 / 10);
        INPUT i[3] = {}; i[0].type = INPUT_KEYBOARD; i[0].ki.wVk = VK_CONTROL; i[1].type = INPUT_MOUSE; i[1].mi.dwFlags = MOUSEEVENTF_WHEEL; i[1].mi.mouseData = WHEEL_DELTA * 3; i[2] = i[0]; i[2].ki.dwFlags = KEYEVENTF_KEYUP;
        SendInput(1, i, sizeof *i); Sleep(100); SendInput(1, i + 1, sizeof *i); SetTimer(h, 4, 500, nullptr); }
      if (w == 4) { KillTimer(h, 4); INPUT i = {}; i.type = INPUT_KEYBOARD; i.ki.wVk = VK_CONTROL; i.ki.dwFlags = KEYEVENTF_KEYUP; SendInput(1, &i, sizeof i); }
      if (w == 9) { KillTimer(h, 9); DestroyWindow(h); }
      if (w == 7) { // prueba automática: saca una foto y un resumen, y se cierra
        KillTimer(h, 7); web->ExecuteScript(L"JSON.stringify({pc:__t.DSK,canciones:__t.S.name,canales:__t.S.ch.length,bloques:__t.S.clips.length,sonando:!!__t.play,audio:__t.eng?.x.state,motor:__t.PN&&__t.PN.est(),hora:__t.eng?.x.currentTime,nivel:Math.max(...(__t.eng?.pk||[0])),paso:+__t.posNow().toFixed(1),voces:__t.eng?.v.size,ancho:innerWidth,alto:innerHeight,zoomAntes:window.zp0,zoom:+__t.bw.toFixed(1),lineas:__t.LNS.length,carpetas:typeof showDirectoryPicker,cuadro:window.fr_&&+(fr_.sort((a,b)=>a-b)[fr_.length*.9|0]).toFixed(1),gpu:(()=>{try{const g=document.createElement('canvas').getContext('webgl');return g.getParameter(g.getExtension('WEBGL_debug_renderer_info').UNMASKED_RENDERER_WEBGL)}catch(e){return 0}})()})",
          Callback<ICoreWebView2ExecuteScriptCompletedHandler>([](HRESULT, LPCWSTR j) -> HRESULT {
            FILE *f = nullptr; if (!_wfopen_s(&f, (prueba + L"\\motor.txt").c_str(), L"w") && f) { fprintf(f, "%s\n", audio_informe().c_str()); fclose(f); f = nullptr; } _wfopen_s(&f, (prueba + L"\\resultado.txt").c_str(), L"w, ccs=UTF-8"); if (f) { fwprintf(f, L"%s\n", j); fclose(f); }
            ComPtr<IStream> s; SHCreateStreamOnFileEx((prueba + L"\\foto.png").c_str(), STGM_CREATE | STGM_WRITE, 0, TRUE, nullptr, &s);
            web->CapturePreview(COREWEBVIEW2_CAPTURE_PREVIEW_IMAGE_FORMAT_PNG, s.Get(), Callback<ICoreWebView2CapturePreviewCompletedHandler>([s](HRESULT) -> HRESULT { s->Commit(0); DestroyWindow(win); return S_OK; }).Get()); return S_OK; }).Get()); }
      return 0;
    case WM_DESTROY: audio_cerrar(); vst_cerrar(); if (ctl) ctl->Close(); web = nullptr; ctl = nullptr; PostQuitMessage(0); return 0;
  }
  return DefWindowProcW(h, m, w, l);
}

static void falta() {
  if (prueba.empty() && MessageBoxW(win, L"Falta un componente de Windows (WebView2) que Pulso necesita para mostrar su pantalla.\n\n¿Abrir la página de Microsoft para instalarlo?", L"Pulso", MB_YESNO | MB_ICONINFORMATION) == IDYES)
    ShellExecuteW(nullptr, L"open", L"https://developer.microsoft.com/microsoft-edge/webview2/", nullptr, nullptr, SW_SHOWNORMAL);
  DestroyWindow(win);
}
// el motor nativo se enciende cuando la página lo pide; si Windows no lo permite, suena el del navegador
static void motor() {
  if (mem) { vst_reinicio(); audio_pagina(); } else { ComPtr<ICoreWebView2Environment12> e; if (FAILED(amb.As(&e)) || FAILED(e->CreateSharedBuffer(TOTAL, &mem))) return; BYTE *p = nullptr; if (FAILED(mem->get_Buffer(&p))) return; int sr = audio_frecuencia(); vst_motor(sr); audio_abrir(p, sr); }
  ComPtr<ICoreWebView2_17> w; if (SUCCEEDED(web.As(&w))) w->PostSharedBufferToScript(mem.Get(), COREWEBVIEW2_SHARED_BUFFER_ACCESS_READ_WRITE, L"{}");
}
static HRESULT creada(HRESULT hr, ICoreWebView2Controller *c) {
  if (FAILED(hr) || !c) { falta(); return S_OK; }
  ctl = c; ctl->get_CoreWebView2(&web); ComPtr<ICoreWebView2Controller2> c2; if (SUCCEEDED(ctl.As(&c2))) c2->put_DefaultBackgroundColor({255, 18, 16, 18});
  ComPtr<ICoreWebView2Settings> s; web->get_Settings(&s); s->put_AreDefaultContextMenusEnabled(FALSE); s->put_AreDevToolsEnabled(FALSE); s->put_IsStatusBarEnabled(FALSE); s->put_IsZoomControlEnabled(FALSE); s->put_AreDefaultScriptDialogsEnabled(FALSE);
  ComPtr<ICoreWebView2Settings3> s3; if (SUCCEEDED(s.As(&s3))) s3->put_AreBrowserAcceleratorKeysEnabled(FALSE);
  ComPtr<ICoreWebView2_3> w3; if (FAILED(web.As(&w3))) { falta(); return S_OK; }
  w3->SetVirtualHostNameToFolderMapping(L"pulso.example", (dirApp + L"\\web").c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_DENY_CORS);
  w3->SetVirtualHostNameToFolderMapping(L"entrada.example", (dirDatos + L"\\entrada").c_str(), COREWEBVIEW2_HOST_RESOURCE_ACCESS_KIND_ALLOW);
  // solo la interfaz puede usar el micrófono, y nada puede llevar la ventana a otra dirección
  web->add_PermissionRequested(Callback<ICoreWebView2PermissionRequestedEventHandler>([](ICoreWebView2 *, ICoreWebView2PermissionRequestedEventArgs *a) -> HRESULT {
    LPWSTR u = nullptr; COREWEBVIEW2_PERMISSION_KIND k; a->get_Uri(&u); a->get_PermissionKind(&k); bool ok = u && !wcsncmp(u, L"https://pulso.example", 21); CoTaskMemFree(u);
    a->put_State(ok && (k == COREWEBVIEW2_PERMISSION_KIND_MICROPHONE || k == COREWEBVIEW2_PERMISSION_KIND_MULTIPLE_AUTOMATIC_DOWNLOADS || k == COREWEBVIEW2_PERMISSION_KIND_AUTOPLAY || k == COREWEBVIEW2_PERMISSION_KIND_FILE_READ_WRITE) ? COREWEBVIEW2_PERMISSION_STATE_ALLOW : COREWEBVIEW2_PERMISSION_STATE_DENY); return S_OK; }).Get(), nullptr);
  web->add_NavigationStarting(Callback<ICoreWebView2NavigationStartingEventHandler>([](ICoreWebView2 *, ICoreWebView2NavigationStartingEventArgs *a) -> HRESULT {
    LPWSTR u = nullptr; a->get_Uri(&u); if (u && wcsncmp(u, L"https://pulso.example/", 22)) a->put_Cancel(TRUE); CoTaskMemFree(u); return S_OK; }).Get(), nullptr);
  web->add_NewWindowRequested(Callback<ICoreWebView2NewWindowRequestedEventHandler>([](ICoreWebView2 *, ICoreWebView2NewWindowRequestedEventArgs *a) -> HRESULT { return a->put_Handled(TRUE); }).Get(), nullptr);
  web->add_NavigationCompleted(Callback<ICoreWebView2NavigationCompletedEventHandler>([](ICoreWebView2 *, ICoreWebView2NavigationCompletedEventArgs *) -> HRESULT {
    if (listo) return S_OK; listo = true;
    if (!pendiente.empty()) SetTimer(win, 6, 1200, nullptr); // primero termina de cargar la canción anterior
    if (pruebaVst) { std::ifstream f(dirApp + L"\\prueba_vst.js", std::ios::binary); std::stringstream z; z << f.rdbuf(); std::string u = z.str(); int k = MultiByteToWideChar(CP_UTF8, 0, u.data(), (int)u.size(), nullptr, 0); wstring j(k, 0); MultiByteToWideChar(CP_UTF8, 0, u.data(), (int)u.size(), &j[0], k); web->ExecuteScript((L"setTimeout(()=>{" + j + L"},7000)").c_str(), nullptr); return S_OK; }
    if (!prueba.empty()) { web->ExecuteScript(L"setTimeout(()=>{__t.A.play();window.zp0=__t.bw;window.fr_=[];let l=0;const f=t=>{if(l)fr_.push(t-l);l=t;requestAnimationFrame(f)};requestAnimationFrame(f)},6000)", nullptr); SetTimer(win, 7, 12000, nullptr); SetTimer(win, 5, 8000, nullptr); } return S_OK; }).Get(), nullptr);
  web->add_WebMessageReceived(Callback<ICoreWebView2WebMessageReceivedEventHandler>([](ICoreWebView2 *, ICoreWebView2WebMessageReceivedEventArgs *a) -> HRESULT {
    LPWSTR u = nullptr, m = nullptr; a->get_Source(&u); if (u && !wcsncmp(u, L"https://pulso.example/", 22) && SUCCEEDED(a->TryGetWebMessageAsString(&m)) && m) { if (!wcscmp(m, L"motor")) motor(); else if (m[0] == L'v' && m[1] == L'\t') { if (!prueba.empty() && !wcscmp(m, L"v\tmatar")) vst_matar(); else if (!prueba.empty() && !wcscmp(m, L"v\tfoto")) CloseHandle(CreateFileW((prueba + L"\\foto.pide").c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, 0, nullptr)); else vst_pagina(m); } else if (!prueba.empty() && !wcsncmp(m, L"prueba\t", 7)) { FILE *f = nullptr; _wfopen_s(&f, (prueba + L"\\vst.txt").c_str(), L"w, ccs=UTF-8"); if (f) { fwprintf(f, L"%s\n", m + 7); fclose(f); } DestroyWindow(win); } } CoTaskMemFree(u); CoTaskMemFree(m); return S_OK; }).Get(), nullptr);
  auto ir = [] { medir(); web->Navigate(HOST); ctl->MoveFocus(COREWEBVIEW2_MOVE_FOCUS_REASON_PROGRAMMATIC); };
  ComPtr<ICoreWebView2Environment12> e12; ComPtr<ICoreWebView2_17> w17; if (!sinMotor && SUCCEEDED(amb.As(&e12)) && SUCCEEDED(web.As(&w17)) && SUCCEEDED(web->AddScriptToExecuteOnDocumentCreated(rapido ? L"window.PCN=1;try{localStorage.buf='rapido'}catch(e){}" : L"window.PCN=1", Callback<ICoreWebView2AddScriptToExecuteOnDocumentCreatedCompletedHandler>([ir](HRESULT, LPCWSTR) -> HRESULT { ir(); return S_OK; }).Get()))) return S_OK;
  ir(); return S_OK;
}

int WINAPI wWinMain(HINSTANCE hi, HINSTANCE, PWSTR, int show) {
  SetProcessDpiAwarenessContext(DPI_AWARENESS_CONTEXT_PER_MONITOR_AWARE_V2); if (FAILED(CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED))) return 1;
  int n = 0; LPWSTR *a = CommandLineToArgvW(GetCommandLineW(), &n); for (int i = 1; i < n; i++) { if (!wcsncmp(a[i], L"--prueba=", 9)) prueba = a[i] + 9; else if (!wcscmp(a[i], L"--sin-motor")) sinMotor = true; else if (!wcscmp(a[i], L"--prueba-vst")) pruebaVst = true; else if (!wcscmp(a[i], L"--rapido")) rapido = true; else if (PathFileExistsW(a[i])) { wchar_t f[MAX_PATH]; if (GetFullPathNameW(a[i], MAX_PATH, f, nullptr)) pendiente = f; } } LocalFree(a);
  // una sola ventana: si ya está abierta, le pasa el proyecto
  HANDLE uno = CreateMutexW(nullptr, TRUE, L"Pulso.DAW"); if (GetLastError() == ERROR_ALREADY_EXISTS) { if (HWND o = FindWindowW(CLS, nullptr)) { if (!pendiente.empty()) { COPYDATASTRUCT c{1, (DWORD)((pendiente.size() + 1) * 2), (void *)pendiente.c_str()}; SendMessageTimeoutW(o, WM_COPYDATA, 0, (LPARAM)&c, SMTO_ABORTIFHUNG, 3000, nullptr); } if (IsIconic(o)) ShowWindow(o, SW_RESTORE); SetForegroundWindow(o); } return 0; }
  wchar_t e[MAX_PATH]; GetModuleFileNameW(nullptr, e, MAX_PATH); PathRemoveFileSpecW(e); dirApp = e; dirDatos = carpeta(FOLDERID_LocalAppData) + L"\\Pulso"; SHCreateDirectoryExW(nullptr, (dirDatos + L"\\entrada").c_str(), nullptr);
  WNDCLASSEXW c{sizeof c}; c.lpfnWndProc = proc; c.hInstance = hi; c.hCursor = LoadCursor(nullptr, IDC_ARROW); c.hIcon = LoadIconW(hi, MAKEINTRESOURCEW(1)); c.hIconSm = c.hIcon; c.lpszClassName = CLS; RegisterClassExW(&c);
  win = CreateWindowExW(0, CLS, L"Pulso", WS_OVERLAPPEDWINDOW, CW_USEDEFAULT, CW_USEDEFAULT, 1440, 900, nullptr, nullptr, hi, nullptr); BOOL osc = TRUE; DwmSetWindowAttribute(win, 20, &osc, sizeof osc);
  WINDOWPLACEMENT w{sizeof w}; DWORD z = sizeof w; bool hay = RegGetValueW(HKEY_CURRENT_USER, KEY, L"ventana", RRF_RT_REG_BINARY, nullptr, &w, &z) == ERROR_SUCCESS && z == sizeof w && w.length == sizeof w;
  if (hay && prueba.empty()) { if (w.showCmd == SW_SHOWMINIMIZED) w.showCmd = SW_SHOWNORMAL; SetWindowPlacement(win, &w); } else ShowWindow(win, prueba.empty() ? SW_SHOWMAXIMIZED : show); UpdateWindow(win);
  vst_iniciar(win, dirApp, dirDatos, [](const wstring &s) { if (web) web->PostWebMessageAsString(s.c_str()); });
  SetEnvironmentVariableW(L"WEBVIEW2_ADDITIONAL_BROWSER_ARGUMENTS", L"--autoplay-policy=no-user-gesture-required");
  HRESULT r = CreateCoreWebView2EnvironmentWithOptions(nullptr, (dirDatos + L"\\web").c_str(), nullptr, Callback<ICoreWebView2CreateCoreWebView2EnvironmentCompletedHandler>([](HRESULT hr, ICoreWebView2Environment *v) -> HRESULT {
    if (FAILED(hr) || !v) { falta(); return S_OK; } amb = v; return v->CreateCoreWebView2Controller(win, Callback<ICoreWebView2CreateCoreWebView2ControllerCompletedHandler>(creada).Get()); }).Get()); if (FAILED(r)) falta();
  MSG m; while (GetMessageW(&m, nullptr, 0, 0) > 0) { TranslateMessage(&m); DispatchMessageW(&m); } CoUninitialize(); (void)uno; return 0;
}
