// What the port's Super Sonic does when his rank is shown, for the ranks under the best (super_ranks.c).
#pragma once
#include <stdint.h>

// The game's numbers for a rank.
enum { RANK_C, RANK_B, RANK_A, RANK_S };
// A model like his has been given its pose: `part` of this one goes over it, `seconds` after the rank was shown.
void super_rank_pose(uint32_t model, int rank, float seconds, float part);
