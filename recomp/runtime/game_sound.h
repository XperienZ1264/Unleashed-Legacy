// The options menu's volumes for music and effects, and its language for the voices, in Sonic
// Unleashed (game_sound.c). The mixer (ax.c) asks on every list of voices.
#pragma once
#include <stdint.h>

// Before a list is mixed: finds which of the mixer's voices play music now, and puts the chosen
// language's files in the disc's table.
void game_sound_look(void);
// Makes the game's list of its texts' files again when it's of another language than the one
// chosen now. The list is at this address, and the language is the game's number for it.
void game_texts_language(uint32_t at, int language);
// How loud the voice of the mixer at this address is to be, of 256.
int game_sound_gain(uint32_t address);
// How loud the console's own effects are to be, of 256.
int game_sound_effects(void);
// Whether the game's surround sound is to be heard as it is in headphones (binaural.c).
int game_sound_headphones(void);

// Whether the Werehog's common fights leave the stage's music on (experiment_battle_music.py).
int battle_music_off(void);
// Ends what still sounds of a sound that is about to be played again. The first address is the
// game's own list of the sounds it plays.
void game_sound_again(uint32_t sounds, uint32_t number);
