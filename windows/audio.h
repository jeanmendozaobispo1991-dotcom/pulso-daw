#pragma once
#include <cstdint>
#include <string>
int audio_frecuencia();              // la de la salida de Windows (48000 si no hay salida)
void audio_abrir(uint8_t *mem, int sr); void audio_pagina(); void audio_cerrar(); std::string audio_informe();
