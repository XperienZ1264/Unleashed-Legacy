// EXPERIMENT for Sonic Unleashed (RSVE8P): the words of the title screen drawn by the port, with
// one more than the game has, to close it (title_menu.c, recomp/translate/experiment_title_menu.py).
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// For the title, each frame of its screen: its object, what the game read of the pad and whether it
// is far enough to be chosen from. Returns what to do.
enum { TITLE_MOVED = 1, TITLE_ACCEPTED = 2 };
int title_menu_frame(uint32_t menu, uint32_t pad, int ready);
void title_menu_leaves(void);  // Each frame, once nobody did anything for a while and the film is coming back.
// A flat piece of the picture is about to be drawn: the left half of the sky is taken up to the edge.
void title_piece_reaches(uint32_t piece);

int title_menu_covers(void);  // The game's words are left out, and what the mouse is on isn't for it to look for.
int title_menu_mouse(void);   // The mouse is in use over it, so the system's cursor is shown.

// For the window's picture, as pause_menu.h has them.
int title_menu_wanted(uint64_t now, unsigned *serial);
void title_menu_draw(UiCanvas *canvas, uint64_t now);

void window_close(void);  // window.c
