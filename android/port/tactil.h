// Los botones en la pantalla (java/.../Botones.java), que pads.c hace pasar por un mando de Xbox.
#pragma once
#include <stdint.h>
typedef struct { uint32_t buttons; float left[2], right[2]; int triggers[2]; } TouchState;  // Las palancas, con y hacia abajo como en SDL.
TouchState touch_state(void);
void touch_show(int shown);
void touch_start_pressed(int down);  // El gesto de volver atras de Android vale por START.
