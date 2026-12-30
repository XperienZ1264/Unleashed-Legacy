// Sonic Unleashed (RSVE8P): the words beside the buttons at the bottom of the world map, in the language
// chosen in the options at once (footer_words.c).
#pragma once
#include <stdint.h>

void footer_words_see(uint32_t address, const uint8_t *source, uint32_t bytes);  // For the textures (gx_texture.c): a picture is being read.
void footer_words_step(void);  // Each frame of the map, on the game's thread.
