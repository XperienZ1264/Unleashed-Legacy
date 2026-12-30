// The blur of modern Sonic's boost (modern_blur.c), called by the game's code where
// experiment_modern_moves.py changed it, on the game's thread.
#pragma once
#include <stdint.h>

void modern_blur_boosting(void);                        // The game goes on with a boost: once a frame while there is one.
void modern_blur_update(uint32_t sonic, float seconds);  // Once a frame, with its length.
int modern_blur_follows(uint32_t sonic);                // Whether the next is wanted of him.
void modern_blur_drawn(uint32_t world, uint32_t view);  // Sonic is being drawn: his matrix, and the camera's.
int modern_blur_on(void);                              // It is showing, so the Wii's own shouldn't.
