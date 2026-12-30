// EXPERIMENT for Sonic Unleashed (RSVE8P): a stage's pause menu drawn by the port, in a modern
// game only, blue for Sonic by day and purple for the Werehog (pause_menu.c,
// recomp/translate/experiment_map_screens.py). The game's own goes on running underneath, unseen.
// Two smaller ones look the same: what to do after failing a mission (recomp/translate/
// experiment_modern_screens.py) and a cutscene's pause (cutscene_menu.c).
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

// For the title, each frame the game is paused: the menu's object, what the game read of the pad
// and what the menu is like.
enum { PAUSE_NIGHT = 1, PAUSE_TWO = 2 /* Its third entry isn't there. */, PAUSE_ONE = 4 /* Nor the second. */, PAUSE_WORLD = 8 /* The third is the world map, not a town. */, PAUSE_SAFE = 16 /* Nothing is lost by leaving. */, PAUSE_IS_OPEN = 32 };
void pause_menu_frame(uint32_t menu, uint32_t pad, int about);
int pause_menu_sound(void);    // Whether to make the one for moving.
void pause_menu_closes(void);
int pause_menu_hurries(void);   // Whether the game's own animations of it, which aren't seen, are not waited for.

// For one of the smaller ones, each frame it is open: which of its two entries is chosen, and whether
// it has been accepted. Returns the one to be on, which the mouse may change, and what is pressed on
// `pad` with the mouse on nothing is taken from it, or with no pad told with PAUSE_ELSEWHERE.
typedef enum { PAUSE_OF_STAGE, PAUSE_RETRY /* Again, or give up. */, PAUSE_FILM /* On, or skip. */ } PauseKind;
enum { PAUSE_ELSEWHERE = 2 };
int pause_menu_choice(PauseKind kind, int night, uint32_t pad, int chosen, int accepted);
void pause_menu_choice_ends(void);

// The game's after failing a mission, each frame: its object. Returns whether the port's is over it.
int pause_menu_retry(uint32_t result, uint32_t pad, int night);

int pause_menu_aims(void);     // What the mouse is on isn't for the game to look for.
int pause_menu_covers(void);   // The game's own is left out.
int pause_menu_mouse(void);    // The mouse is in use over it, so the system's cursor is shown.

// For the window's picture, as map_screens.h has them.
int pause_menu_wanted(uint64_t now, unsigned *serial);
void pause_menu_draw(UiCanvas *canvas, uint64_t now);
