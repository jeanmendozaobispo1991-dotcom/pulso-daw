// Lado de Pulso: abre los procesos de plugins, les pasa las órdenes de la pantalla y une su sonido con el motor
#pragma once
#include <windows.h>
#include <string>
#include <vector>
void vst_iniciar(HWND ventana, const std::wstring &programa, const std::wstring &datos, void (*aPagina)(const std::wstring &));
void vst_pagina(const std::wstring &orden); // orden que llega de la pantalla
void vst_proceso(const COPYDATASTRUCT *c);  // respuesta que llega de un proceso de plugins
void vst_aviso(WPARAM w, LPARAM l);         // un proceso se cerró, o avanzó la búsqueda
void vst_reinicio(); void vst_volver(); void vst_frente(bool); bool vst_mio(DWORD hilo); void vst_cerrar(); void vst_matar(); void vst_motor(double sr);
struct Proceso; void vst_procesos(std::vector<Proceso> &); // los que están abiertos, con el nombre de su plugin
enum { WM_VST = WM_APP + 7 };
