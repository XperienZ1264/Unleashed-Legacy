// Redraws a small picture of the game's interface larger, with its edges as sharp as the new
// size allows: letters, frames, arcs and icons made for a television of 480 lines (ui_sharp.c).
#pragma once
#include <stdint.h>

// `out` holds width * times by height * times pixels of plain RGBA, as `rgba` has. Returns 0
// when there was no memory for it.
int ui_sharp_enlarge(const uint8_t *rgba, int width, int height, int times, uint8_t *out);
// After that, for the map's labels with a photograph on them: gives it back its softer look. Returns 0 for any other picture.
int ui_sharp_is_labels(const uint8_t *rgba, int width, int height);
int ui_sharp_labels(const uint8_t *rgba, int width, int height, int times, uint8_t *out);
// The same for a sheet of long white arcs, which are too flat for that: their edges are drawn again as curves.
int ui_sharp_arcs(const uint8_t *rgba, int width, int height, int times, uint8_t *out);
