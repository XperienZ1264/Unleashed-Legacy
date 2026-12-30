// EXPERIMENT for Sonic Unleashed (RSVE8P): the small words the game has painted in pictures (the names of
// stages at night and their missions), which are too small to be redrawn from the picture itself: written
// anew with a font's letters, in a modern game only (sharp_words.c).
#pragma once
#include <stdint.h>

// `hash` is that of the picture's own bytes (sharp_menus.c). `out` gets it `times` larger, in RGBA. Returns 0,
// with nothing written, when it isn't one of those. From any thread.
int sharp_words_write(uint64_t hash, uint32_t width, uint32_t height, uint32_t times, uint8_t *out);
// And for one already enlarged in `out`: writes again the word over the star of a record, if it is that picture.
void sharp_words_star(uint64_t hash, uint32_t width, uint32_t times, uint8_t *out);
