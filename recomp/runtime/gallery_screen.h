// EXPERIMENT for Sonic Unleashed (RSVE8P): the gallery's screens drawn by the port, in a modern game
// only: what there is of each kind, and an illustration, a song or a document opened (gallery_screen.c,
// recomp/translate/experiment_map_screens.py). The game's own go on running underneath, unseen.
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// For the title, each frame of the gallery: its object, what the game read of the pad, and where the
// game's small data is. Returns whether to make the sound of moving, and which kind to go to, from 1 on, times 16.
enum { GALLERY_MOVES = 1, GALLERY_KIND = 16 };
int gallery_screen_frame(uint32_t gallery, uint32_t pad, uint32_t small_data);

int gallery_screen_covers(void);  // It is what is seen, so the mouse is its own to look at.
int gallery_screen_mouse(void);   // The mouse is in use over it, so the system's cursor is shown.

// For the window's picture, as map_screens.h has them.
int gallery_screen_wanted(uint64_t now, unsigned *serial);
void gallery_screen_draw(UiCanvas *canvas, uint64_t now);
