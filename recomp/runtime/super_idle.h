// What Super Sonic does when he has been standing for a while (super_idle.c).
#pragma once
#include <stdint.h>

// His model has been given its pose, `seconds` after the last one.
void super_idle_pose(uint32_t model, float seconds, int his);
// The shapes of hands he shows, a bit each from `first`: his own while he does one of these, or the same as asked.
uint32_t super_idle_hands(uint32_t shown, uint32_t first);
// How long ago his energy burst out of him, in seconds, or less than 0.
float super_idle_burst(void);
