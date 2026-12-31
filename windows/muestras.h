#pragma once
#include <windows.h>
#include <string>
enum { WM_MUES = WM_APP + 10 };
// carpetas de samples del usuario: se eligen con la ventana de Windows o se sueltan sobre Pulso
void muestras_preparar(HWND ventana, const std::wstring &datos, void (*aPagina)(const std::wstring &), void (*mapear)(const std::wstring &nombre, const std::wstring &carpeta));
void muestras_orden(const std::wstring &); void muestras_aviso(WPARAM); void muestras_agregar(const std::wstring &carpeta);
