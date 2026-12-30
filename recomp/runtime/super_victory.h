// The port's Super Sonic wins a stage as the game's own does (super_victory.c).
#pragma once
#include <stdint.h>

// How far each of his models is into it: how much of it is shown, from 0 to 1, and its seconds.
// And of his reaction to a rank under the best, which follows it.
typedef struct { float shown, seconds, reaction, since; } SuperVictory;
// The movement he wins with, as it is in his folder on the disc. A copy is kept.
void super_victory_learn(const uint8_t *file, uint32_t size);
// A model like his has been given its pose, `seconds` after the last one. Whether it is him.
// With the best rank he keeps his pose; with the others his reaction to it follows (super_ranks.c).
void super_victory_pose(SuperVictory *victory, uint32_t model, float seconds, int his);
// For the title: the results show this rank, by the game's number, and Sonic is about to react to it.
void super_victory_rank(int rank);
// The shapes of hands he shows, a bit each from `first`: his own while he wins, or the same as asked.
uint32_t super_victory_hands(uint32_t shown, uint32_t first);
