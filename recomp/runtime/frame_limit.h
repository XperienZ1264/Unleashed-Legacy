// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: how many frames a second the game
// runs at, from 1 to 60, changed while it plays. See frame_limit.c.
#pragma once
#include <stdint.h>

// What the title asks, on the game's thread (recomp/translate/experiment_fps.py).
void frame_limit_stage(void);          // A stage is working out a frame.
uint32_t frame_limit_fields(void);     // How many of the screen's fields the frame lasts.
uint32_t frame_limit_ticks(void);      // How many of the Wii's frames, 30 a second, end in it: at 60, none and one in turns.
int frame_limit_waited(void);          // Asked over and over as the frame waits for them: whether to stop waiting.
double frame_limit_next(int loading);  // As the frame ends: the game's time step for the next, in fields.
