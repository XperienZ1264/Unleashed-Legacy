// Rings that Sonic has taken go with him for a moment and then fly to the counter, as on the
// Xbox 360 (modern_rings.c). Asked by the game's code, on the game's thread, through
// translate/experiment_modern_moves.py. All are addresses of the game's.
#pragma once
#include <stdint.h>

void modern_rings_sonic(uint32_t sonic);                  // Modern Sonic, in a stage, once a frame.
void modern_rings_sonic_at(uint32_t sonic, uint32_t world);  // Someone is about to be drawn there.
void modern_rings_taken(uint32_t ring);                   // He has just taken this ring.
void modern_rings_reach(int boosts, const float *place);   // Where he is, and whether he boosts, once a frame.
int modern_rings_touched(uint32_t matrix);                // Whether he takes the ring that is there, for he boosts by it.
void modern_rings_update(float seconds);                  // The rings' own update, once a frame.
int modern_rings_flying(void);
void modern_rings_forget(void);                           // A saved state was loaded.
void modern_rings_draw(uint32_t rings, uint32_t view);    // The game's list of rings is about to be drawn.
