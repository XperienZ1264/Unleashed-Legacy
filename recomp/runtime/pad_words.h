// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: the game's warnings about its
// controller, saying the one the player chose.
//
// As it starts the game says which controller its settings are for, and it stops when that one
// goes away: "the Classic Controller", "the Wii Remote". On this port neither is what the
// player holds, so the same warnings name the controller chosen in the options (pad_icons.h):
// Xbox, Switch Pro, PlayStation, or the keyboard and mouse, in the game's six languages.
#pragma once

// From the title, on the game's thread, as the warnings' file is about to be read and as a
// warning is about to open, since another controller may have been chosen in between
// (recomp/translate/experiment_pad_words.py).
void pad_words_write(void);
