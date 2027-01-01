// Reparte tareas del motor entre varios núcleos. Los ayudantes solo trabajan mientras se calcula un tramo de audio; el resto del tiempo duermen.
#pragma once
void hilos_iniciar(int n);            // n: hilos en total, contando el de audio; 0: según el equipo
void hilos_par(int n, void (*f)(int)); // hace f(0) … f(n - 1) entre todos y vuelve cuando terminan
void hilos_soltar();                  // fin del tramo: los ayudantes vuelven a dormir
int hilos_total();
double hilos_reloj();                 // segundos
