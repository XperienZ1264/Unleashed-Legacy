// EXPERIMENT for Sonic Unleashed (RSVE8P): what is shown while something loads, drawn by the port, in
// a modern game only: a globe of light with its orbits, and the word in letters that come and go in
// a wave. Blue for Sonic by day and purple for the Werehog (loading_screen.c, recomp/translate/
// experiment_modern_screens.py). The game's own goes on running, unseen.
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// For the title, each frame it draws its own: whether the globe is there and whether it is open.
enum { LOADING_GLOBE = 0x10, LOADING_OPEN = 0x80 };
int loading_screen_frame(int shown, int night);

// For the window's picture, as pause_menu.h has them.
int loading_screen_wanted(uint64_t now, unsigned *serial);
void loading_screen_draw(UiCanvas *canvas, uint64_t now);
