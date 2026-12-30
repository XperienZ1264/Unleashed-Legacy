// Sonic Unleashed's boost gauge as one bar that drains smoothly, for the modern boost
// (boost_bar.c, recomp/translate/experiment_modern_boost.py).
#pragma once
#include <stddef.h>
#include <stdint.h>

// The game's HUD, each frame while the modern boost is on: how full the gauge is, 0 to 1.
void boost_bar_level(float level);
void boost_bar_forget(void);  // The modern boost was switched off or on: the pictures are the Wii's until it says so again.

// Egg Lancer's opening, each frame, and whether it is on: until it ends Sonic runs no faster than the
// original one does at the start of a stage. At the modern boost's speed he ran past the boss.
void boss_opening(void);
int boss_opening_on(void);

// For gx_texture.c, as pad_pictures.h: a key that changes when a picture is painted anew,
// and the painting itself.
uint64_t boost_bar_key(uint32_t address);
int boost_bar_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height);

// For gx_draw.c: a draw of four vertices about to be sent, with the texture its first map
// reads, given by its first vertex's position (x, y, z), the matrix it is placed with and the bytes from one vertex to the
// next. When it is the line, its corners go to the slanted window's.
void boost_bar_shape(float *first, size_t stride, int count, int matrix, uint32_t texture);
// Right after that draw: Super Sonic's bar shines on what is around it. Returns whether it drew anything.
int boost_bar_shine(void);
