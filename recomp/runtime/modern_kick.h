// The Xbox 360's low kick on the Wii's Sonic (modern_kick.c). Asked by the game's code, on the
// game's thread, through translate/experiment_modern_moves.py.
#pragma once
#include <stdint.h>

#include "own_kick.h"

int modern_kick_ready(void);      // Whether the player's file with the kick is there.
float modern_kick_length(void);   // How long the kick lasts, in seconds.
// Sonic is about to be drawn: with this model, this matrix (his place in the world) and this
// one (the camera's), all of them addresses. While he kicks, its trail is drawn too.
void modern_kick_drawn(uint32_t sonic, uint32_t model, uint32_t world, uint32_t view);
// A model has just been given its pose: Sonic's gets the kick's.
void modern_kick_pose(uint32_t model);
// The skeleton of a model like his, whose nodes are at this address.
void modern_kick_rest(uint32_t nodes, OwnKickBone *bones);
