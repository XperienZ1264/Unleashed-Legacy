// The Xbox 360's boost sound for Sonic Unleashed's modern boost (boost_sound.c,
// recomp/translate/experiment_modern_boost.py, recomp/tools/x360_boost_sound.py).
#pragma once
#include <stdint.h>

// The game, when a modern boost starts: plays the sound from its start. Returns 0 when there
// is no sound to play (its file isn't there), so the game keeps its own.
int boost_sound_play(void);

// For audio.c: adds the sound, while it plays, to a block of stereo samples at 32 kHz.
void boost_sound_mix(int16_t *stereo, uint32_t frames);

// The shock wave that bursts out from Sonic as a modern boost starts, recreated after the
// Xbox 360's: started by the game with the sound (whether or not the sound is there), and
// drawn over the finished picture by gx_vulkan_post.c. boost_wave_age gives the seconds since
// it started, or a negative number when none is running.
void boost_wave_start(void);
float boost_wave_age(void);
enum { BOOST_WAVE_MILLISECONDS = 450 };
