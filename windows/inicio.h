#pragma once
#include <windows.h>
// pantalla de inicio: el logo solo, flotando sobre el escritorio, mientras Pulso termina de abrir
void inicio_abrir(HINSTANCE h);
void inicio_avance(int porciento, const wchar_t *texto);
void inicio_cerrar();
