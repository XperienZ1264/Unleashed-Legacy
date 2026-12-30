// Super Sonic runs into a wall in his boost (super_wall.c).
#pragma once
#include <stdint.h>

// It lasts this long, and he is let go before the end.
#define SUPER_WALL_LETS_GO 2.0f
#define SUPER_WALL_SECONDS 2.25f
// For the title, once a frame: how far he is into it, in seconds, or less than 0.
void super_wall_at(float seconds);
// His model has been given its pose. This one goes over it.
void super_wall_pose(uint32_t model);
// Which of his hands are shown, a bit each from `first` on: as they come without it.
uint32_t super_wall_hands(uint32_t shown, uint32_t first);
