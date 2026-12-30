// The letters of the fonts that come with Windows as shapes to be written at any size and in any
// place, down to a part of a pixel, for the game's own texts and signs (sharp_letters.c, sharp_words.c).
#pragma once
#include <stdint.h>

enum { FACE_PLAIN, FACE_SPORT, FACE_SPORT_LEANING, FACE_SERIF, FACE_SERIF_LEANING, FACES };

// How much ink there is above and to the left of each corner of its pixels, so what falls in any box is
// four of them away. The measures are by the font's size: where it reaches up and down from the line it
// stands on, how far it is from where the pen is, and how far the pen goes.
typedef struct { int w, h; float left, top, bottom, right, advance; const uint32_t *sum; } LetterShape;

const LetterShape *letter_shape(int face, int code);  // 0 when the font hasn't got it. A space has no size.
// Writes one with its ink's edges (left, top, right, bottom) there, over what is on a plane: only where it
// covers more. `step` is from a pixel to the next in bytes.
void letter_write(const LetterShape *shape, const float edge[4], uint8_t *plane, int step, int wide, int high);
