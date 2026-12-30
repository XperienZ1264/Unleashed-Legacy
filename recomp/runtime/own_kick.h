// The port's own low kick for modern Sonic, when there is no Xbox 360 disc to take one from.
#ifndef OWN_KICK_H
#define OWN_KICK_H
#include <stdint.h>

// bones: for each of his 55 bones, its parent (or -1) and where it is and how it is turned at
// rest, from the model's root. Returns [frame][bone][place 3, turn 4], as modern_kick.c plays it
// (places from rest, in the parent's axes; a turn of all zeros leaves the bone to the game).
typedef struct { int parent; float place[3], turn[3][3]; } OwnKickBone;
float *own_kick_movement(const OwnKickBone *bones, uint32_t *frames);

// The trail's picture and the flash's, RGBA, to be freed.
uint8_t *own_kick_trail(int *width, int *height);
uint8_t *own_kick_flash(int *width, int *height);
#endif
