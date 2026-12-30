// Words in the lettering of Sonic Unleashed's pause menu (menu_letters.h).
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "menu_letters.h"
#include "ui_canvas.h"

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// White and heavy letters: capitals 17.6 high, small letters from 5, and only those the added
// row needs. Each is a few shapes laid in order, by their edges (left, top, right, bottom):
//   B a frame with round corners   F a filled box   E a box taken away
//   D a slanted upright, from the middle of its top to the middle of its bottom
//   d the same, thin               b a thin frame
typedef struct { uint32_t letter; float width; const char *shapes; } Letter;
static const Letter heavy_letters[] = {
  {'a', 12, "b0,5,12,17.6 F7.8,5,12,17.6"},
  {'b', 12, "b0,5,12,17.6 F0,0,4.2,17.6"},
  {'c', 11, "b0,5,16,17.6 E11,4,17,18"},
  {'e', 12, "b0,5,12,17.6 E7.8,12.4,12.1,14.4 F3,10.2,11.4,12.4"},
  {'f', 8, "F1.6,1,5.8,17.6 F2.6,0,8,3.2 F0,5,7.6,8.2"},
  {'g', 12, "b0,5,12,17.6 F7.8,5,12,20 F3,18.4,11.2,20.6"},
  {'i', 4.2f, "F0,5,4.2,17.6 F0,0,4.2,3"},
  {'k', 11.6f, "F0,0,4.2,17.6 D9.2,5,4.4,11.4 D4.6,9.4,9.4,17.6"},
  {'l', 4.2f, "F0,0,4.2,17.6"},
  {'m', 18, "b0,5,11.1,23 b6.9,5,18,23 E0,17.6,18.1,23.1 F0,5,4.2,17.6"},
  {'n', 12, "b0,5,12,23 E0,17.6,12.1,23.1 F0,5,4.2,17.6"},
  {'o', 12, "b0,5,12,17.6"},
  {'p', 12, "b0,5,12,17.6 F0,5,4.2,21.2"},
  {'q', 12, "b0,5,12,17.6 F7.8,5,12,21.2"},
  {'r', 10, "b0,5,10,23 E0,11,10.1,23.1 F0,5,4.2,17.6"},
  {'s', 11.6f, "b0,5,16,12.9 E11.4,4,17,13 b-4,9.7,11.6,17.6 E-5,9,0,18"},
  {'t', 8.6f, "F1.6,0.6,5.8,16.4 F0,5,8.4,8.2 F2.6,14.4,8.6,17.6"},
  {'u', 12, "b0,-2,12,17.6 E-0.1,-2.1,12.1,5"},
  {'z', 10.8f, "F0,5,10.6,8.2 F0,14.4,10.8,17.6 D8.2,6.6,2.6,16"},
  {'C', 13.4f, "B0,0,18,17.6 E13.4,-1,19,18"},
  {'P', 13, "B0,0,13,11.4 F0,0,4.2,17.6"},
  {'S', 13, "B0,0,18,10.7 E12.8,-1,19,11 B-5,6.9,13,17.6 E-6,6,0,18"},
};

// A face: its letters, the row's line their tops are on, the space between them and for a
// space, how thick frames, slants and thin frames are (upright, then bar), how large marks
// are, the size and middle line of Japanese, and whether each letter is drawn apart from the
// one before it.
typedef struct {
  const Letter *letters;
  size_t count;
  float top, gap, space, upright, bar, thin, thin_bar, slant, thin_slant, round, mark, japanese, japanese_middle;
  int apart;
} Face;
static const Face heavy_face = {heavy_letters, sizeof heavy_letters / sizeof heavy_letters[0], 2.4f, 2, 8, 4.2f, 3.8f, 4.2f, 3.2f, 4.2f, 4.2f, 2, 1.5f, 20, 12, 1};
static const Face *const face = &heavy_face;

static const struct { uint32_t letter, base; char mark; } marked[] = {
  {0xe1, 'a', '/'}, {0xe9, 'e', '/'}, {0xed, 0x131, '/'}, {0xf3, 'o', '/'}, {0xfa, 'u', '/'}, {0xc9, 'E', '/'}, {0xcd, 'I', '/'}, {0xd3, 'O', '/'},
  {0xe0, 'a', '`'}, {0xe8, 'e', '`'}, {0xec, 0x131, '`'}, {0xf2, 'o', '`'}, {0xf9, 'u', '`'}, {0xc0, 'A', '`'},
  {0xe2, 'a', '^'}, {0xea, 'e', '^'}, {0xee, 0x131, '^'}, {0xf4, 'o', '^'}, {0xfb, 'u', '^'},
  {0xe4, 'a', ':'}, {0xf6, 'o', ':'}, {0xfc, 'u', ':'}, {0xc4, 'A', ':'}, {0xd6, 'O', ':'}, {0xdc, 'U', ':'}, {0xf1, 'n', '~'}, {0xe7, 'c', ','}, {0xd1, 'N', '~'}, {0xc7, 'C', ','},
};

// A row is drawn four times larger, each point in or out, and brought down to size.
enum { FINE = 4, ROW_WIDE = 380, FINE_WIDE = ROW_WIDE * FINE, FINE_HIGH = 27 * FINE };
static uint8_t fine[FINE_HIGH][FINE_WIDE];

typedef struct { float left, stretch; } Pen;
// Small words are drawn on the same line as the others: their size, and how much lower they start.
static float size = 1, lower;

static void fill(Pen pen, float x0, float y0, float x1, float y1, float round, int on) {
  x0 = (pen.left + x0 * pen.stretch) * FINE, x1 = (pen.left + x1 * pen.stretch) * FINE;
  y0 = (face->top + lower + y0 * size) * FINE, y1 = (face->top + lower + y1 * size) * FINE, round *= FINE;
  for (int y = (int)ceilf(y0 - 0.5f); y < FINE_HIGH && (float)y + 0.5f < y1; y++) {
    if (y < 0) continue;
    for (int x = (int)ceilf(x0 - 0.5f); x < FINE_WIDE && (float)x + 0.5f < x1; x++) {
      if (x < 0) continue;
      float px = (float)x + 0.5f, py = (float)y + 0.5f;
      float dx = px < x0 + round ? x0 + round - px : px > x1 - round ? px - x1 + round : 0;
      float dy = py < y0 + round ? y0 + round - py : py > y1 - round ? py - y1 + round : 0;
      if (dx * dx + dy * dy <= round * round || (!dx && !dy)) fine[y][x] = (uint8_t)on;
    }
  }
}

static void frame(Pen pen, float x0, float y0, float x1, float y1, float upright, float bar) {
  // Only the ring is set, so what is under its middle stays.
  static uint8_t before[FINE_HIGH][FINE_WIDE];
  memcpy(before, fine, sizeof fine);
  fill(pen, x0, y0, x1, y1, face->round, 2);
  fill(pen, x0 + upright, y0 + bar, x1 - upright, y1 - bar, 0.5f, 3);
  for (int y = 0; y < FINE_HIGH; y++) for (int x = 0; x < FINE_WIDE; x++) fine[y][x] = fine[y][x] == 2 ? 1 : fine[y][x] == 3 ? before[y][x] : fine[y][x];
}

static void slant(Pen pen, float x0, float y0, float x1, float y1, float upright) {
  for (int y = 0; y < FINE_HIGH; y++) {
    float at = (((float)y + 0.5f) / FINE - face->top - lower) / size;
    if (at < y0 || at > y1) continue;
    float middle = x0 + (x1 - x0) * (at - y0) / (y1 - y0);
    // Wider across the more it leans, to look as thick.
    float half = upright / 2 * sqrtf(1 + 0.6f * (x1 - x0) * (x1 - x0) / ((y1 - y0) * (y1 - y0)));
    for (int x = 0; x < FINE_WIDE; x++) if (fabsf((((float)x + 0.5f) / FINE - pen.left) / pen.stretch - middle) <= half) fine[y][x] = 1;
  }
}

static const Letter *letter_for(uint32_t code) {
  for (size_t i = 0; i < face->count; i++) if (face->letters[i].letter == code) return &face->letters[i];
  return 0;
}

static uint32_t next_code(const char **text) {
  const uint8_t *at = (const uint8_t *)*text;
  uint32_t code = *at++;
  if (code >= 0xc0 && *at) code = (code & 31) << 6 | (*at++ & 63);
  *text = (const char *)at;
  return code;
}

static uint32_t base_of(uint32_t code, char *mark) {
  *mark = 0;
  for (size_t i = 0; i < sizeof marked / sizeof marked[0]; i++) if (marked[i].letter == code) return *mark = marked[i].mark, marked[i].base;
  return code;
}

static float words_width(const char *text) {
  float width = 0;
  while (*text) {
    char mark;
    const Letter *letter = letter_for(base_of(next_code(&text), &mark));
    width += (letter ? letter->width : face->space) + face->gap;
  }
  return width > 0 ? width - face->gap : 0;
}

static void draw_words(const char *text, float left, float stretch) {
  static uint8_t others[FINE_HIGH][FINE_WIDE];
  while (*text) {
    char mark;
    uint32_t code = base_of(next_code(&text), &mark);
    const Letter *letter = letter_for(code);
    if (letter) {
      Pen pen = {left, stretch};
      if (face->apart) memcpy(others, fine, sizeof fine), memset(fine, 0, sizeof fine);
      for (const char *at = letter->shapes; *at;) {
        char shape = *at++, *end;
        float v[4];
        for (int i = 0; i < 4; i++) v[i] = strtof(at, &end), at = *end == ',' ? end + 1 : end;
        while (*at == ' ') at++;
        switch (shape) {
        case 'B': frame(pen, v[0], v[1], v[2], v[3], face->upright, face->bar); break;
        case 'b': frame(pen, v[0], v[1], v[2], v[3], face->thin, face->thin_bar); break;
        case 'F': fill(pen, v[0], v[1], v[2], v[3], 0, 1); break;
        case 'E': fill(pen, v[0], v[1], v[2], v[3], 0, 0); break;
        case 'D': slant(pen, v[0], v[1], v[2], v[3], face->slant); break;
        case 'd': slant(pen, v[0], v[1], v[2], v[3], face->thin_slant); break;
        }
      }
      float middle = letter->width / 2, top = code < 'a' ? -3.6f : 0, k = face->mark;
      if (mark == '/') slant(pen, middle + 1.4f * k, top, middle - 0.6f * k, top + 2 * k, 2.4f * k);
      if (mark == '`') slant(pen, middle - 1.4f * k, top, middle + 0.6f * k, top + 2 * k, 2.4f * k);
      if (mark == '^') slant(pen, middle, top, middle - 2.2f * k, top + 2 * k, 1.8f * k), slant(pen, middle, top, middle + 2.2f * k, top + 2 * k, 1.8f * k);
      if (mark == ':') fill(pen, middle - 3.4f * k, top, middle - 1 * k, top + 1.6f * k, 0, 1), fill(pen, middle + 1 * k, top, middle + 3.4f * k, top + 1.6f * k, 0, 1);
      if (mark == '~') fill(pen, middle - 3.4f * k, top + 0.4f * k, middle + 0.6f * k, top + 1.6f * k, 0, 1), fill(pen, middle - 0.6f * k, top + 0.9f * k, middle + 3.4f * k, top + 2.1f * k, 0, 1);
      if (mark == ',') fill(pen, middle - 1 * k, 11, middle + 1 * k, 13, 0, 1), fill(pen, middle - 2 * k, 12.8f, middle + 0.6f * k, 14, 0, 1);
      for (int y = 0; face->apart && y < FINE_HIGH; y++) for (int x = 0; x < FINE_WIDE; x++) fine[y][x] |= others[y][x];
    }
    left += ((letter ? letter->width : face->space) + face->gap) * stretch;
  }
}

// Japanese is written with the computer's own face for it.
static void draw_japanese(const char *text, float x, float room, int align) {
  static UiCanvas canvas;
  UiTextStyle style = {.size = face->japanese * FINE, .bold = 1, .color = 0xffffffff, .align = align, .japanese = 1};
  float width = ui_text_width(text, &style);
  if (width > room * FINE) style.size *= room * FINE / width;
  ui_canvas_size(&canvas, FINE_WIDE, FINE_HIGH);
  ui_text(&canvas, x * FINE, face->japanese_middle * FINE, text, &style);
  for (int y = 0; y < FINE_HIGH; y++) for (int px = 0; px < FINE_WIDE; px++) if (canvas.pixels[(y * FINE_WIDE + px) * 4 + 3] > 127) fine[y][px] = 1;
}

static void draw_fitted(const char *text, int japanese, float left, float middle, float room) {
  if (japanese) {
    int plain = 1;
    for (const char *at = text; *at; at++) plain &= !(*at & 0x80);
    if (!plain) { draw_japanese(text, middle ? middle : left, room, middle ? UI_ALIGN_CENTER : UI_ALIGN_LEFT); return; }
  }
  float width = words_width(text), stretch = width > room ? room / width : 1;
  draw_words(text, middle ? middle - width * stretch / 2 : left, stretch);
}

void menu_letters_heavy(const char *text, int japanese, uint8_t cover[MENU_LETTERS_HEAVY_HIGH][MENU_LETTERS_HEAVY_WIDE]) {
  pthread_mutex_lock(&lock);
  memset(fine, 0, sizeof fine);
  draw_fitted(text, japanese, 0, MENU_LETTERS_HEAVY_WIDE / 2.0f, MENU_LETTERS_HEAVY_WIDE - 4);
  for (int y = 0; y < MENU_LETTERS_HEAVY_HIGH; y++) {
    for (int x = 0; x < MENU_LETTERS_HEAVY_WIDE; x++) {
      int in = 0;
      for (int at = 0; at < FINE * FINE; at++) in += fine[y * FINE + at / FINE][x * FINE + at % FINE] == 1;
      cover[y][x] = (uint8_t)(in * 255 / (FINE * FINE));
    }
  }
  pthread_mutex_unlock(&lock);
}
