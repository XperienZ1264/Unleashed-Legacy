// What is behind the options menu, drawn by the console over the game's own screen, which is a
// picture 480 lines high: the arcs above and below, the footer's lines and the title.
#pragma once
#include "ui_canvas.h"

// Fills the canvas, whose scale says how many pixels a unit is, 1024 units being its height.
// Returns 0 if the title has a letter there's no drawing for, and then leaves it out.
int menu_scenery(UiCanvas *canvas, const char *title);
// Puts the title on scenery drawn without one (""): the same picture, only drawing where the title is.
int menu_scenery_title(UiCanvas *canvas, const char *title);
