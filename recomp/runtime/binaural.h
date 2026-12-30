// Surround sound for ordinary headphones: the mixer's four channels, before they're folded
// into Dolby Pro Logic II, heard as loudspeakers around the head.
#pragma once
#include <stdint.h>

#define BINAURAL_SAMPLES 96  // One of the mixer's steps.

// Turns the front left and right into what the two ears hear, with the rear pair added.
// Volumes are the mixer's own, of 0x8000, one for each sample.
void binaural_mix(int32_t *left, int32_t *right, const int32_t *rear_left, const int32_t *rear_right, const uint16_t *volumes);
