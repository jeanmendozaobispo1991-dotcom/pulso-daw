#pragma once
#include <windows.h>
#include <functional>
#include <string>
#include <vector>
enum { WM_MIDI = WM_APP + 9 };
// teclados y controladores MIDI
void midi_preparar(HWND ventana, void (*aPagina)(const std::wstring &));
void midi_orden(const std::wstring &); void midi_mensajes(); void midi_revisar(); void midi_cerrar();
// cuánto usa cada parte de Pulso
struct Proceso { DWORD pid; std::wstring tipo, nombre; }; // tipo: P programa, W pantalla, V plugin
std::wstring consumo(const std::vector<Proceso> &);
