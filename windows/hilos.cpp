#include "hilos.h"
#include <atomic>
#include <cstdint>
#include <thread>
#include <immintrin.h>
#ifdef _WIN32
#define NOMINMAX
#include <windows.h>
#include <avrt.h>
static HANDLE sem = nullptr;
static void dormir() { WaitForSingleObject(sem, INFINITE); }
static void despertar(int n) { ReleaseSemaphore(sem, n, nullptr); }
static void ceder() { SwitchToThread(); }
double hilos_reloj() { static const double k = [] { LARGE_INTEGER f; QueryPerformanceFrequency(&f); return 1. / f.QuadPart; }(); LARGE_INTEGER c; QueryPerformanceCounter(&c); return c.QuadPart * k; }
static int nucleos() { DWORD_PTR p = 0, s = 0; int n = 0; if (GetProcessAffinityMask(GetCurrentProcess(), &p, &s)) for (; p; p &= p - 1) n++; return n ? n : (int)std::thread::hardware_concurrency(); }
#else
#include <chrono>
#include <semaphore.h>
static sem_t sem;
static void dormir() { while (sem_wait(&sem)) {} }
static void despertar(int n) { while (n--) sem_post(&sem); }
static void ceder() { std::this_thread::yield(); }
double hilos_reloj() { return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
static int nucleos() { return (int)std::thread::hardware_concurrency(); }
#endif
// Un solo número guarda todo el reparto: vuelta (24 bits), siguiente tarea (20) y cuántas hay (20). Así un ayudante atrasado
// nunca toma una tarea de la vuelta siguiente creyendo que es de esta.
static std::atomic<uint64_t> turno{0}; static std::atomic<int> hechas{0}; static std::atomic<bool> activo{false}; static std::atomic<void (*)(int)> que{nullptr};
static int total = 1; static bool abierta = false;
static bool una() {
  uint64_t t = turno.load(std::memory_order_acquire);
  for (;;) { const uint32_t i = (uint32_t)(t >> 20) & 0xfffff, n = (uint32_t)t & 0xfffff; if (i >= n) return false;
    if (turno.compare_exchange_weak(t, t + (1ull << 20), std::memory_order_acq_rel, std::memory_order_acquire)) { que.load(std::memory_order_relaxed)((int)i); hechas.fetch_add(1, std::memory_order_acq_rel); return true; } }
}
static void ayudante() {
#ifdef _WIN32
  DWORD x = 0; HANDLE a = AvSetMmThreadCharacteristicsW(L"Pro Audio", &x); if (a) AvSetMmThreadPriority(a, AVRT_PRIORITY_HIGH); else SetThreadPriority(GetCurrentThread(), THREAD_PRIORITY_TIME_CRITICAL);
#endif
  _mm_setcsr(_mm_getcsr() | 0x8040);
  for (;;) { dormir(); int v = 0; while (activo.load(std::memory_order_acquire)) if (una()) v = 0; else if (++v < 4000) _mm_pause(); else ceder(); }
}
void hilos_iniciar(int n) {
  if (total > 1) return; const int h = nucleos(); if (n < 1) n = h <= 2 ? 1 : h <= 4 ? h - 1 : h - 2 < 12 ? h - 2 : 12; // siempre queda lugar para la pantalla y los plugins
  if (n < 2) return;
#ifdef _WIN32
  sem = CreateSemaphoreW(nullptr, 0, 1 << 20, nullptr); if (!sem) return;
#else
  sem_init(&sem, 0, 0);
#endif
  total = n; for (int i = 1; i < n; i++) std::thread(ayudante).detach();
}
int hilos_total() { return total; }
void hilos_par(int n, void (*f)(int)) {
  if (total < 2 || n < 2) { for (int i = 0; i < n; i++) f(i); return; }
  if (!abierta) { abierta = true; activo.store(true, std::memory_order_release); despertar(total - 1); }
  que.store(f, std::memory_order_relaxed); hechas.store(0, std::memory_order_relaxed); const uint64_t g = (turno.load(std::memory_order_relaxed) >> 40) + 1; turno.store((g & 0xffffff) << 40 | (uint64_t)n, std::memory_order_release);
  while (una()) {}
  for (int v = 0; hechas.load(std::memory_order_acquire) < n;) if (++v < 2000) _mm_pause(); else { ceder(); v = 1900; }
}
void hilos_soltar() { if (abierta) { abierta = false; activo.store(false, std::memory_order_release); } }
