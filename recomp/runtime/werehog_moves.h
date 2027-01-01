// EXPERIMENT for Sonic Unleashed (RSVE8P): the Werehog throws what he holds with the button on
// the left, and with his modern style dashes with the right trigger (werehog_moves.c,
// translate/experiment_werehog_moves.py). Chip's lines about it, and about the shoulder buttons.
#pragma once
#include <stdint.h>

// The game is about to show, over the Werehog, the sign for something he can take hold of: a pole, a
// bar, a ledge, a door. 1 and 2 are the button to do it with, the others a stick or nothing.
void werehog_prompt(uint32_t sign);
int werehog_target(void);              // Whether there is something of the sort before him now.

int werehog_throws(void);              // Asked by the game while he holds something: whether to throw it.
// Told by the game once it has read the Werehog's stick. `movement` is the part of him that keeps
// it. Starts the dash, and ends it.
void werehog_dash(uint32_t movement);
// The most speed he may have while he runs without the dash, of which the game says `most`. `step` is
// the time since the last, in thirtieths of a second.
double werehog_slows(double most, double step);

void werehog_advice(uint32_t file);     // A file of Chip's lines is about to be read.
void werehog_advice_again(void);        // A saved state was loaded, with lines already read.
