// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the port's own file select, drawn
// over the game's, with whether each game is played with the modern Sonic or the original one
// (save_select.c, recomp/translate/experiment_save_select.py).
//
// The game's file select goes on running underneath, whole but unseen: it moves the cursor, asks
// its questions, plays its sounds and writes the saves. This one reads where it is and draws it.
#pragma once
#include <stdint.h>

#include "ui_canvas.h"

enum { SAVE_SLOTS = 6 };

// For the title. Each frame of the file select, with its object: 1 when it should hand over what
// each game holds. Then what to do: a sound to make, 1 for moving and 2 for accepting. And
// whether the game's own drawing of the screen is left out.
int save_select_frame(uint32_t menu);
void save_select_data(int slot, int lives, int suns, int moons);
void save_select_totals(int suns, int moons);
int save_select_sound(void);
int save_select_hides(void);
// Whether the game's own screen, unseen under this one, is on its way from one thing to another: what it moves can be there at once.
int save_select_hurries(void);
int save_select_there(void);  // On that screen, even when a notice of the game's own or a save being written covers it.
// Whether a notice of the game's own is left out, by its number.
int save_select_quiet(uint32_t notice);

// For the settings (video_menu.c), whose file says which of the two file selects is shown.
extern int save_select_original;
// Whether that way, for Sonic and for the Werehog, can be changed: it is chosen as a game is created, and the one being played
// changes it only once everything in it is done.
int save_select_mode_locked(int playing);
// Whether the game being played has earned Super Sonic: the best rank in every stage and boss, and every mission done.
int save_select_super(void);
// Sonic is about to come into a stage: the modern one can change into Super Sonic once that is earned.
void save_select_prize(void);
// The options changed the way the game being played is played.
void save_select_mode_changed(int style, int werehog);

// For the window's picture: whether it is on the screen, with a number that changes when it
// must be drawn again, and its drawing.
int save_select_wanted(uint64_t now, unsigned *serial);
void save_select_draw(UiCanvas *canvas, uint64_t now);
int save_select_showing(void);
int save_select_mouse(void);  // The mouse is in use over it, so the system's cursor is shown.
