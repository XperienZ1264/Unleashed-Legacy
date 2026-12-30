// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: "SSonic", the modern Sonic with the game's own Super
// Sonic's looks (super_sonic.c, recomp/translate/experiment_super_sonic.py).
#pragma once
#include <stdint.h>

// For the title, as it opens a folder of files it has read and unpacked: where it is in its memory.
void super_sonic_opens(uint32_t folder);

// Where in the game's memory what the port adds for him is: his effects' file, and before it what the title keeps of them.
// After it, the modern Sonic's own looks, which come back when Super Sonic runs out of rings.
enum { SUPER_SONIC_KEPT = 0x936f0000u, SUPER_SONIC_EFFECTS = 0x93700000u, SUPER_SONIC_PLAIN = 0x93740000u };
int super_sonic_on(void);     // Whether he is the one chosen.
void super_sonic_prepares(void);  // Has his files read ahead, before a stage asks for them.
int super_sonic_shown(void);  // Whether the Sonic being played is him right now.

// For the title: whether the Sonic in this frame is him, which of the two Sonic is to look like from here on, and whether
// his looks were put in the stage's memory at all.
void super_sonic_seen(int is);
void super_sonic_looks(int super);
int super_sonic_in(void);
int super_sonic_fights(void);  // The stage is a fight with a boss.
int super_sonic_away(void);  // The fight with Dark Gaia: the game has a Super Sonic of its own there, and the port's stays out of it.
// How fast he can go, with these rings, where the modern Sonic would go at `usual`.
float super_sonic_speed(float usual, int rings, int boosts);

// For the title: how he goes, once a frame, and that a model's pose for this frame is worked out: his quills are written over it.
void super_sonic_moves(float speed, int boosts);
float super_sonic_boosts(void);  // How much he is in his boost, from 0 to 1: it takes a moment to come and go.
void super_sonic_leaves(float part);  // He goes back to being the modern Sonic: from 0 to 1.
float super_sonic_steps(uint32_t model, float rate);  // How fast a movement is played.
void super_sonic_pose(uint32_t model, float seconds);
