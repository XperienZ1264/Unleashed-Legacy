// The names of Sonic Unleashed's stages, read from the disc in the language of the game's texts
// (stage_names.c), for the screens the port draws itself (map_screens.c).
#pragma once
#include <stdint.h>

enum { STAGE_COUNTRIES = 8, STAGE_NAMES = 30 };

// On the game's thread, which is the one that reads the disc: gets them ready, once for each
// language. Returns 0 when they aren't there or don't look as expected.
int stage_names_ready(int language);
// By the game's order of countries and of what is in each. Empty when there's none.
const char *stage_name(int country, int item);
// What a mission asks for, in one line or two: its text by the number the game has for the mission.
int mission_text(uint32_t number);
const char *mission_says(int text);
