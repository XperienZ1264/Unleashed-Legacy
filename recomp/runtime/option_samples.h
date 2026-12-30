// Pictures of the game that show what each video option does, beside its words in the options
// menu (options_menu.c). They are the player's own, taken from the game, in muestras-opciones.bin
// beside the settings (recomp/tools/option_samples.py makes it), and there are none without it.
#pragma once
#include "options_state.h"
#include "options_words.h"
#include "ui_canvas.h"

// Draws the picture for a row as the settings are now, inside a box. Returns 0 when there is
// none for it. `percent` is the picture's resolution against the window's.
int option_samples_draw(UiCanvas *canvas, OptionRow row, int percent, float x, float y, float width, float height);
