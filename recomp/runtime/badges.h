// The two Sonics' heads and the medals of the sun and the moon, as the game has beside its counts
// of lives and medals. The port's are drawn from shapes, for modern games; the game's own, small
// pictures read from the disc, are for the games kept as on the Wii (save_select.c).
#pragma once
#include "ui_canvas.h"

enum { BADGE_DAY, BADGE_NIGHT, BADGE_SUN, BADGE_MOON, BADGES };
enum { BADGE_TURNS = 8 };  // The pictures the game has of a medal as it turns, the first seen from the front.
// In a square of side `size`, placed in it as the game's are in theirs, a sixteenth of the sheet.
void badge(UiCanvas *c, int which, int turn, float x, float y, float size);
// Super Sonic's head, in the place of the day Sonic's.
void badge_super(UiCanvas *c, float x, float y, float size);
// A medal alone, by its middle and radius.
void badge_medal(UiCanvas *c, int which, float x, float y, float r);

// On the game's thread: reads the game's own from the disc, once.
void badges_load(int language);
// One of them in a square, whole. Returns 0 when it couldn't be read.
int badge_original(UiCanvas *c, int which, float x, float y, float size);
