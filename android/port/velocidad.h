// Pedirle mas velocidad a Android (opcion "Alto rendimiento" de Video, velocidad.c).
#pragma once
#include <stdint.h>
extern int velocidad_pedida;  // Lo que dice la opcion.
void velocidad_cuadro(float cuadro_ms, float ocioso_ms);  // En el hilo del juego, una vez por cuadro.
void velocidad_hilo_graficos(void);
void velocidad_grafica(uint64_t ns);  // Lo que tardo la tarjeta en unas ordenes.
