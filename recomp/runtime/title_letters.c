// The titles' letters (title_letters.h).
#include <math.h>
#include <string.h>

#include "title_letters.h"

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// Letters 42 high, put together from boxes and four-sided pieces.
enum { END, ADD, CUT, SLANT };
enum { TL = 1, TR = 2, BR = 4, BL = 8, ROUND = 15 };
typedef struct { int what; float v[8]; int corners; } Piece;  // Boxes: left, top, right, bottom, radius.
typedef struct { const char *name; float wide; Piece pieces[8]; } Letter;
static const Letter letters[] = {
  {"O", 42, {{ADD, {0, 0, 42, 42, 11}, ROUND}, {CUT, {13, 11, 29, 31, 2}, ROUND}}},
  {"P", 41, {{ADD, {0, 0, 41, 28, 10}, TR | BR}, {ADD, {0, 0, 13, 42}}, {CUT, {13, 10, 28, 18, 2}, TR | BR}}},
  {"C", 39, {{ADD, {0, 0, 39, 42, 11}, TL | BL}, {CUT, {13, 11, 80, 31, 2}, TL | BL}}},
  {"I", 13, {{ADD, {0, 0, 13, 42}}}},
  {"T", 38, {{ADD, {0, 0, 38, 11}}, {ADD, {12.5f, 0, 25.5f, 42}}}},
  {"N", 43, {{ADD, {0, 0, 12, 42}}, {ADD, {31, 0, 43, 42}}, {SLANT, {0, 0, 14, 0, 43, 42, 29, 42}}}},
  {"E", 37, {{ADD, {0, 0, 37, 42}}, {CUT, {13, 10.5f, 80, 16}}, {CUT, {13, 26, 80, 31.5f}}}},
  {"S", 41, {{ADD, {0, 0, 41, 26, 10}, TL | BL}, {CUT, {13, 10, 80, 16}}, {ADD, {9, 16, 41, 42, 10}, TR | BR}, {ADD, {0, 32, 20, 42}}, {CUT, {-40, 26, 28, 32}}}},
  {"Z", 40, {{ADD, {0, 0, 40, 11}}, {ADD, {0, 31, 40, 42}}, {SLANT, {24, 10, 40, 10, 16, 32, 0, 32}}}},
  {"A", 42, {{ADD, {0, 0, 42, 42, 11}, TL | TR}, {CUT, {13, 11, 29, 19, 2}, ROUND}, {CUT, {13, 29, 29, 80}}}},
  {"B", 41, {{ADD, {0, 0, 41, 42, 10}, TR | BR}, {CUT, {13, 10, 28, 16, 2}, TR | BR}, {CUT, {13, 26, 28, 32, 2}, TR | BR}}},
  {"D", 42, {{ADD, {0, 0, 42, 42, 13}, TR | BR}, {CUT, {13, 11, 29, 31, 4}, TR | BR}}},
  {"F", 36, {{ADD, {0, 0, 36, 42}}, {CUT, {13, 10.5f, 80, 17}}, {CUT, {13, 27.5f, 80, 80}}}},
  {"G", 41, {{ADD, {0, 0, 41, 42, 11}, TL | BL}, {CUT, {13, 11, 80, 31, 2}, TL | BL}, {ADD, {28, 18, 41, 42}}, {ADD, {21, 18, 41, 26}}}},
  {"H", 42, {{ADD, {0, 0, 13, 42}}, {ADD, {29, 0, 42, 42}}, {ADD, {0, 16, 42, 26.5f}}}},
  {"J", 38, {{ADD, {0, 0, 38, 42, 11}, BL | BR}, {CUT, {-40, -40, 25, 27}}, {CUT, {13, 20, 25, 31, 2}, BL | BR}}},
  {"K", 43, {{ADD, {0, 0, 13, 42}}, {SLANT, {10, 21, 27, 0, 43, 0, 25, 22}}, {SLANT, {10, 19, 24, 19, 43, 42, 27, 42}}}},
  {"L", 36, {{ADD, {0, 0, 13, 42}}, {ADD, {0, 31, 36, 42}}}},
  {"M", 54, {{ADD, {0, 0, 12.5f, 42}}, {ADD, {41.5f, 0, 54, 42}}, {SLANT, {0, 0, 15, 0, 33, 33, 21, 33}}, {SLANT, {39, 0, 54, 0, 33, 33, 21, 33}}}},
  {"Q", 44, {{ADD, {0, 0, 42, 42, 11}, ROUND}, {CUT, {13, 11, 29, 31, 2}, ROUND}, {SLANT, {22, 24, 35, 24, 47, 45, 34, 45}}}},
  {"R", 42, {{ADD, {0, 0, 41, 28, 10}, TR | BR}, {ADD, {0, 0, 13, 42}}, {CUT, {13, 10, 28, 18, 2}, TR | BR}, {SLANT, {15, 24, 30, 24, 43, 42, 27, 42}}}},
  {"U", 42, {{ADD, {0, 0, 42, 42, 11}, BL | BR}, {CUT, {13, -40, 29, 31, 2}, BL | BR}}},
  {"V", 45, {{SLANT, {0, 0, 14.5f, 0, 29, 42, 16, 42}}, {SLANT, {30.5f, 0, 45, 0, 29, 42, 16, 42}}}},
  {"W", 64, {{SLANT, {0, 0, 13.5f, 0, 24, 42, 11, 42}}, {SLANT, {26, 0, 38, 0, 24, 42, 11, 42}}, {SLANT, {26, 0, 38, 0, 53, 42, 40, 42}}, {SLANT, {50.5f, 0, 64, 0, 53, 42, 40, 42}}}},
  {"X", 44, {{SLANT, {0, 0, 16, 0, 44, 42, 28, 42}}, {SLANT, {28, 0, 44, 0, 16, 42, 0, 42}}}},
  {"Y", 44, {{SLANT, {0, 0, 15, 0, 28.5f, 24, 15.5f, 24}}, {SLANT, {29, 0, 44, 0, 28.5f, 24, 15.5f, 24}}, {ADD, {15.5f, 21, 28.5f, 42}}}},
  {"É", 37, {{ADD, {0, 0, 37, 42}}, {CUT, {13, 10.5f, 80, 16}}, {CUT, {13, 26, 80, 31.5f}}, {SLANT, {18, -14, 31, -14, 22, -5, 12, -5}}}},
  {"Ä", 42, {{ADD, {0, 0, 42, 42, 11}, TL | TR}, {CUT, {13, 11, 29, 19, 2}, ROUND}, {CUT, {13, 29, 29, 80}}, {ADD, {7, -14, 17, -5, 2}, ROUND}, {ADD, {25, -14, 35, -5, 2}, ROUND}}},
  {"Ó", 42, {{ADD, {0, 0, 42, 42, 11}, ROUND}, {CUT, {13, 11, 29, 31, 2}, ROUND}, {SLANT, {21, -14, 34, -14, 25, -5, 15, -5}}}},
  {"Í", 13, {{ADD, {0, 0, 13, 42}}, {SLANT, {6, -14, 19, -14, 10, -5, 0, -5}}}},
  {"-", 22, {{ADD, {0, 16, 22, 26.5f}}}},
  {" ", 13, {{END}}},
  {"オ", 42, {{ADD, {0, 9, 42, 19}}, {ADD, {23, 0, 34, 42}}, {ADD, {19, 34, 30, 42}}, {SLANT, {17, 17, 29, 17, 8, 39, 0, 32}}}},
  {"プ", 46, {{ADD, {0, 6, 36, 16}}, {SLANT, {24, 14, 36, 14, 18, 42, 6, 36}}, {ADD, {32, -5, 47, 10, 7.5f}, ROUND}, {CUT, {37, 0, 42, 5, 2.5f}, ROUND}}},
  {"シ", 42, {{SLANT, {4, 0, 17, 5, 14, 14, 1, 9}}, {SLANT, {1, 14, 14, 19, 11, 28, -2, 23}}, {SLANT, {31, 5, 42, 9, 24, 34, 15, 27}}, {SLANT, {17, 25, 26, 32, 6, 42, 1, 33}}}},
  {"ョ", 31, {{ADD, {0, 12, 31, 42}}, {CUT, {-40, 20, 21, 23.5f}}, {CUT, {-40, 31, 21, 34}}}},
  {"ン", 42, {{SLANT, {3, 3, 18, 10, 14, 20, 0, 13}}, {SLANT, {31, 8, 42, 12, 24, 35, 15, 28}}, {SLANT, {17, 26, 26, 33, 6, 42, 1, 33}}}},
};
enum { LETTERS = sizeof letters / sizeof letters[0] };
static const float LETTER_GAP = 6.5f;

static float to_box(const Piece *p, float x, float y) {
  float cx = (p->v[0] + p->v[2]) / 2, cy = (p->v[1] + p->v[3]) / 2;
  int corner = y < cy ? x < cx ? TL : TR : x < cx ? BL : BR;
  float radius = p->corners & corner ? p->v[4] : 0;
  float qx = fabsf(x - cx) - (p->v[2] - p->v[0]) / 2 + radius, qy = fabsf(y - cy) - (p->v[3] - p->v[1]) / 2 + radius;
  return hypotf(fmaxf(qx, 0), fmaxf(qy, 0)) + fminf(fmaxf(qx, qy), 0) - radius;
}
static float to_slant(const Piece *p, float x, float y) {
  float nearest = 1e9f;
  int inside = 0;
  for (int i = 0, j = 3; i < 4; j = i++) {
    float ax = p->v[j * 2], ay = p->v[j * 2 + 1], dx = p->v[i * 2] - ax, dy = p->v[i * 2 + 1] - ay;
    float t = clamp01(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy));
    nearest = fminf(nearest, hypotf(x - ax - t * dx, y - ay - t * dy));
    if ((ay > y) != (ay + dy > y) && x < ax + (y - ay) / dy * dx) inside = !inside;
  }
  return inside ? -nearest : nearest;
}
static float to_letter(const Letter *letter, float x, float y) {
  float d = 1e9f;
  for (const Piece *p = letter->pieces; p->what != END; p++)
    d = p->what == ADD ? fminf(d, to_box(p, x, y)) : p->what == CUT ? fmaxf(d, -to_box(p, x, y)) : fminf(d, to_slant(p, x, y));
  return d;
}

int title_letters_spell(const char *text, MenuWord *out) {
  *out = (MenuWord){0};
  while (*text && out->count < TITLE_LETTERS_MOST) {
    const Letter *found = 0;
    for (int i = 0; i < LETTERS && !found; i++) if (!strncmp(text, letters[i].name, strlen(letters[i].name))) found = &letters[i];
    if (!found) { *out = (MenuWord){0}; return 0; }
    text += strlen(found->name), out->wide += found->wide + (out->count ? LETTER_GAP : 0);
    out->letter[out->count++] = found;
  }
  return out->count;
}

float title_letters_away(const MenuWord *word, float x, float y) {
  float away = 1e9f;
  for (int i = 0; i < word->count; i++) {
    const Letter *letter = word->letter[i];
    // One that is far to a side can't be the nearest.
    if (x > -away - 8 && x < letter->wide + away + 8) away = fminf(away, to_letter(letter, x, y));
    x -= letter->wide + LETTER_GAP;
  }
  return away;
}
