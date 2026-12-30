// The port's own flight for its Super Sonic (super_flight.c).
#pragma once
#include <stdint.h>

// How far each of his models is into it, from 0 to 1, how much he leans to his left (1) or to his right (-1), how far he is in his sway and in his boost's movement, and how much he holds his arms up. And how far his arms are left as long as they are.
typedef struct { float arms, flying, leaning, swaying, striking, guard; } SuperFlight;
// A model like his has been given its pose, `seconds` after the last one. Whether it is him, and how much he is in his boost, from 0 to 1.
void super_flight_pose(SuperFlight *flight, uint32_t model, float seconds, int his, float boosting);
// For the title: whether he flies now, and so has no steps to be heard.
int super_flight_on(void);
// The movement of the game's own Super Sonic that is used here, from the player's disc: as he flies at Dark Gaia's eye.
void super_flight_learn(const uint8_t *boost, uint32_t boost_size);
// He holds his closed fists at his sides while he stands still. `at` is how far he is in a breath, from 0 to 1.
void super_flight_stands(SuperFlight *flight, uint32_t model, float seconds, int his, float at);
