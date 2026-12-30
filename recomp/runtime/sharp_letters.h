// EXPERIMENT for Sonic Unleashed (RSVE8P): the letters of the game's texts, as sharp as the window
// allows, in a modern game only: the dialogues, what Chip says, the missions' and stages' notices, the
// results and the subtitles (sharp_letters.c).
#pragma once
#include <stdint.h>

// For the textures (gx_texture.c). What a sheet of letters is mixed with to be known by, which changes
// with the window's size and the kind of game. And a larger one with its letters written anew, in memory
// of its own that lasts until the next: 0 for what isn't such a sheet.
uint64_t sharp_letters_key(uint32_t address);
int sharp_letters_dress(uint32_t address, int format, uint8_t **rgba, uint32_t *width, uint32_t *height);
// The same for a sheet that still gets something painted on it (pad_icons.c): `out` holds it `times` larger.
int sharp_letters_enlarge(uint32_t address, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, uint8_t *out);
