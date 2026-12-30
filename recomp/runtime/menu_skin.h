// EXPERIMENT for Sonic Unleashed (RSVE8P): the world map, its list of stages and the file select's
// frame, designed anew for a modern game (menu_skin.c).
#pragma once
#include <stdint.h>

#include "gx.h"

// For the shapes (gx_draw.c), before each is drawn: 1 when it isn't to be, as the port draws its own in its place.
int menu_skin(Vertex *vertices, int count, int strip, unsigned frame);
