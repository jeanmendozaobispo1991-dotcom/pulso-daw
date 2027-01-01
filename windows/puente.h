// Lo que une la pantalla con el motor nativo: una memoria compartida con dos tuberías. Nadie espera a nadie.
//  - órdenes: las escribe la pantalla, las lee y prepara un hilo aparte, y el hilo de audio solo las aplica
//  - medidas: las escribe el hilo de audio, las lee la pantalla cuando dibuja
#pragma once
#include <cstdint>
#include <cstddef>
struct Puente; // definido en puente.cpp, para que el motor no se mezcle con los nombres de Windows
enum { CAB = 4096, ORD = 1 << 23, MED = 1 << 20, TOTAL = CAB + ORD + MED };
// cabecera: enteros de 32 bits, salvo la hora
enum { I_OW, I_OR, I_MW, I_MR, I_ORD, I_MED, I_ESTADO, I_SR, I_CORTES, I_LAT, I_CARGA, I_QUIERE, I_MODO, I_BLOQUE, I_ENT = 20 /* 0 cerrada, 1 abierta, 2 no se pudo */, I_ENTC, I_ENTG, I_ENTX, I_NUC /* núcleos que usa el motor */, I_NIV = 32 /* nivel de cada entrada, en float */, F_HORA = 8 /* en f64 */ };
Puente *pu_nuevo(uint8_t *mem, float sr, int voces); void pu_tope(double carga, double ahora);
void pu_reinicio(Puente *);              // la página se volvió a cargar
bool pu_bombear(Puente *);               // hilo de preparación: devuelve si hubo algo
void pu_audio(Puente *, float *lr, int n); // hilo de audio: n cuadros estéreo intercalados
double pu_hora(Puente *); // hora del motor en el último cuadro entregado
void pu_grabar(Puente *, float *a, size_t max, size_t *n); // para las pruebas
// lo que el motor le pide a los plugins externos
struct VCtx { double tempo, ppq; int64_t muestra; int tocando; };
struct VGan { void (*evento)(int i, int k, int off, int id, int n, double v); void (*tocar)(int i, const VCtx &); void (*juntar)(int i, float *L, float *R); void (*efecto)(int i, float *L, float *R, const VCtx &); };
void pu_vst(const VGan &);
