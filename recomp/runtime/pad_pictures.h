// EXPERIMENT for Sonic Unleashed (RSVE8P), on its own branch: a picture of each controller,
// for the options menu (options_menu.c).
#pragma once
#include <stdint.h>

// The controller a set of button icons is of (PAD_ICONS_..., pad_icons.h), as RGBA: the
// player's own picture of it when there is one, else one drawn here, with nothing empty
// around it. 0 if there is none.
const uint8_t *pad_pictures_of(int style, int *width, int *height);
