// EXPERIMENT for Sonic Unleashed (RSVE8P): "360test", a third Werehog who moves and fights as the
// Xbox 360's (werehog_360.c, translate/experiment_werehog_360.py).
#pragma once
#include <stdint.h>

// The game has worked out a Havok model's pose, once for each step of its time. When it's the
// Werehog's, and he is the 360test one, the Xbox 360's is written over it.
void werehog_360_pose(uint32_t model);

// A Havok model is being drawn, in which pass and layers, where in the world and as seen from where, each three rows
// of four numbers. For the trails of his blows.
void werehog_360_drawn(uint32_t model, uint32_t pass, uint32_t layers, uint32_t world, uint32_t view);

// The buttons the game is about to be given. The Xbox 360 keeps a blow asked for during another for when
// that one ends, and the Wii forgets it: this gives it again then.
uint32_t werehog_360_buttons(uint32_t buttons);
