// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the world map with its menus, and
// the file select's frame, drawn sharp at any size (sharp_menus.c). Only for a game played with
// the modern Sonic: the original one keeps the pictures it always had.
#pragma once
#include <stdint.h>

#include "gx.h"

int sharp_menus_on(void);  // Whether what is being drawn now is one of those screens, in a game that has it.

// For the textures (gx_texture.c). What a picture is mixed with to be known by, which changes when
// its large one is ready. And that one in its place, from memory of its own: 0 while it isn't.
// First, for every picture: tells the ones with words, which are drawn sharp on any screen.
void sharp_menus_see(uint32_t address, const uint8_t *source, uint32_t bytes, uint32_t width, uint32_t height);
uint64_t sharp_menus_key(uint32_t address);
int sharp_menus_dress(uint32_t address, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height);
// The same for a picture that still gets something painted on it (pad_icons.c): copied to `out`.
int sharp_menus_enlarge(uint32_t address, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, uint8_t *out);
void sharp_menus_saw_arcs(void);  // The arcs of those screens are being drawn.
