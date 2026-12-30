// EXPERIMENT for Sonic Unleashed (RSVE8P): the Werehog's mission cards and the moves he learns
// show the button to press as a picture of the player's own controller, or key (button_words.c).
#pragma once
#include <stdint.h>

// The four Classic Controller buttons those texts name, in this order.
enum { WORD_X, WORD_Y, WORD_A, WORD_R, WORD_BUTTONS };

void button_words_read(uint32_t file);   // A file of texts is about to be read by the game.
void button_words_again(void);           // A saved state was loaded, with texts already read.
