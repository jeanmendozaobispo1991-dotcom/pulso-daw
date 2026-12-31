#pragma once
#include <windows.h>
#include <cstdint>
#include <string>
enum { WM_AUD = WM_APP + 8 };
void audio_preparar(HWND ventana, const std::wstring &carpeta, void (*aPagina)(const std::wstring &));
void audio_orden(const std::wstring &); // lo que pide la ventana Audio
void audio_aviso(WPARAM);               // algo cambió: equipos, salida abierta, toma lista
double audio_hora();                    // hora del motor de lo que se está oyendo ahora; 0 si no suena
int audio_frecuencia();              // la elegida, o la de la salida de Windows (48000 si no hay salida)
void audio_abrir(uint8_t *mem, int sr); void audio_pagina(); void audio_cerrar(); std::string audio_informe();
