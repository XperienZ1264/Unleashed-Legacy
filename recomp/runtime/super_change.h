// The modern Sonic becomes Super Sonic in the middle of a stage (super_change.c).
#pragma once
#include <stdint.h>

// It lasts this long. He has turned into Super Sonic from the burst on, and is let go before the end. Where he can't be held still, against a boss, it begins shortly before the burst.
#define SUPER_CHANGE_BURST 1.3f
#define SUPER_CHANGE_LETS_GO 1.95f
#define SUPER_CHANGE_SECONDS 2.2f
#define SUPER_CHANGE_SHORT 1.0f
// For the title, once a frame: how far he is into it, in seconds, or less than 0 when he isn't changing.
void super_change_at(float seconds);
int super_change_on(void);
// For the title, as he is drawn: his matrix and the camera's. The emeralds and their light.
void super_change_drawn(uint32_t world, uint32_t view);
// The light of a burst of his energy as he stands (super_idle.c), over him and over the ground.
void super_idle_drawn(uint32_t world, uint32_t view);

// The way back, as his last ring goes. Light closes in on him, and from the flash on he is Sonic again, whatever he was doing: nothing holds him.
#define SUPER_LEAVES_FLASH 0.2f
#define SUPER_LEAVES_SECONDS 1.4f
// For the title, once a frame: how far he is into it, in seconds, or less than 0.
void super_leaves_at(float seconds);
// Sonic's model, or Super Sonic's, has been given its pose.
void super_change_pose(uint32_t model);
