// Memoria que comparten el motor de Pulso y el proceso aparte donde vive cada plugin. Un bloque de 128 muestras por pedido.
#pragma once
#include <atomic>
#include <cstdint>
enum { VB = 128, VE = 512, VMAX = 256 };
enum { V_OFF, V_ON, V_TONO, V_PAR }; // soltar nota, tocar nota, tono en semitonos, control
struct VEv { int32_t k, off, id, n; double v; }; // id: número de nota o de control
struct Caja {
  std::atomic<uint32_t> listo, pedido, hecho, fuera; // fuera: exportando, sin apuro
  double sr, tempo, ppq; int64_t muestra; int32_t tocando, nEv; std::atomic<uint32_t> latencia, carga; // carga en décimas de %
  VEv ev[VE]; float in[2][VB], out[2][VB];
};
