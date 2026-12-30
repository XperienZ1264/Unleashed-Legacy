// What is behind the options menu (menu_scenery.h). Every curve and letter is worked out for
// each pixel from its distance to the edge, so it is as sharp as the window whatever its size.
// The shapes were measured on the player's own design, 1024 units high.
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "title_letters.h"
#include "menu_scenery.h"

typedef struct { float r, g, b; } Color;
typedef struct { float at; Color color; } Stop;

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float smooth(float from, float to, float v) { v = clamp01((v - from) / (to - from)); return v * v * (3 - 2 * v); }
static void over(Color *under, Color color, float cover) {
  cover = clamp01(cover);
  under->r += (color.r - under->r) * cover, under->g += (color.g - under->g) * cover, under->b += (color.b - under->b) * cover;
}
static Color between(const Stop *stops, int count, float at) {
  if (at <= stops[0].at) return stops[0].color;
  for (int i = 1; i < count; i++) {
    if (at > stops[i].at) continue;
    Color out = stops[i - 1].color;
    over(&out, stops[i].color, (at - stops[i - 1].at) / (stops[i].at - stops[i - 1].at));
    return out;
  }
  return stops[count - 1].color;
}
#define BETWEEN(stops, at) between(stops, (int)(sizeof stops / sizeof stops[0]), at)

// Half an ellipse, its end at `tip` on the middle of the screen. `reach` is half its width,
// with 1 the screen's side; a `depth` below 0 is an arch. Distances grow downwards.
typedef struct { float tip, reach, depth; } Curve;
typedef struct { float y, slant; } Point;
static Point curve_at(Curve c, float side, float half) {
  float t = side / c.reach, root = sqrtf(fmaxf(1 - t * t, 1e-4f));
  float slope = t >= 1 ? 0 : c.depth * t / (root * c.reach * half);
  return (Point){c.tip - c.depth * (1 - root), 1 / sqrtf(1 + slope * slope)};
}
static float below(Point p, float y) { return (y - p.y) * p.slant; }

static void put(UiCanvas *c, int x, int y, Color color) {
  // Dark colors change so slowly from pixel to pixel that they'd show steps: a pattern of
  // four by four evens them out.
  static const uint8_t pattern[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};
  float add = ((float)pattern[(y & 3) * 4 + (x & 3)] + 0.5f) / 16;
  uint8_t *p = c->pixels + ((size_t)y * c->width + x) * 4;
  p[0] = (uint8_t)fminf(color.r + add, 255), p[1] = (uint8_t)fminf(color.g + add, 255), p[2] = (uint8_t)fminf(color.b + add, 255), p[3] = 255;
}

static const float TITLE_Y = 24, TITLE_MARGIN = 40, TITLE_END = 160;
typedef struct { UiCanvas *canvas; const MenuWord *word; const Point (*at)[7]; int left, top, right, bottom; } Part;

// One of every `step` lines of a part of the picture.
static void paint(const Part *part, int first, int step) {
  static const Stop ground[] = {{120, {0, 7, 14}}, {177, {1, 21, 31}}, {500, {0, 24, 34}}, {786, {0, 28, 42}}, {840, {1, 42, 58}}, {882, {1, 45, 63}},
                                {925, {0, 34, 48}}, {946, {2, 44, 63}}, {985, {7, 27, 38}}, {1014, {0, 3, 6}}, {1024, {0, 1, 3}}};
  static const Stop inside[] = {{0, {0, 152, 184}}, {10, {1, 134, 164}}, {40, {1, 92, 117}}, {70, {1, 64, 85}}, {125, {1, 34, 48}}};
  static const Stop ring[] = {{0, {25, 122, 164}}, {0.35f, {32, 129, 169}}, {0.6f, {30, 114, 158}}, {0.78f, {20, 84, 118}}, {1, {7, 28, 40}}};
  static const Stop arch[] = {{0, {15, 122, 166}}, {0.5f, {16, 121, 164}}, {0.87f, {10, 78, 110}}, {1, {14, 60, 78}}};
  static const Stop face[] = {{0, {244, 253, 255}}, {16, {214, 243, 247}}, {21, {168, 220, 228}}, {24, {116, 192, 205}}, {42, {150, 224, 230}}};
  const Color cyan = {90, 246, 250}, blue = {24, 140, 188}, line = {18, 108, 142}, edge = {2, 27, 37}, glow = {52, 222, 234};
  UiCanvas *c = part->canvas;
  const float k = c->scale > 0 ? c->scale : 1, half = (float)c->width / k / 2;
  const int count = part->word->count;
  const float title_wide = part->word->wide, LETTER_HIGH = TITLE_LETTERS_HIGH;
  for (int py = part->top + first; py < part->bottom; py += step) {
    float y = ((float)py + 0.5f) / k;
    Color row = BETWEEN(ground, y);
    for (int px = part->left; px < part->right; px++) {
      const Point *p = part->at[px];
      float x = ((float)px + 0.5f) / k, side = fabsf(x - half) / half;
      // How much of the pixel is below a curve.
#define UNDER(i) clamp01(0.5f + below(p[i], y) * k)
#define STROKE(d, thick) clamp01(0.5f + ((thick) / 2 - fabsf(d)) * k)
      Color color = row;
      float dark = smooth(0.86f, 1, side) * (y < 512 ? 0.85f : 0.85f * (1 - smooth(800, 880, y)));
      over(&color, (Color){0, 0, 0}, dark);
      if (y < TITLE_END) {
        over(&color, (Color){0, 4, 9}, (1 - UNDER(2)));
        over(&color, BETWEEN(ring, side), UNDER(1) * (1 - UNDER(2)));
        float d = below(p[0], y), in = 1 - UNDER(0);
        over(&color, (Color){0, 150, 180}, 0.35f * expf(-fmaxf(d, 0) / 5) * (d > 0) * (1 - smooth(0.5f, 0.75f, side)));
        Color fill = BETWEEN(inside, -d);
        over(&fill, (Color){0, 140, 165}, 0.42f * UNDER(3) * (1 - UNDER(4)) * smooth(0.24f, 0.42f, side) * (0.35f + 0.65f * smooth(0, 60, y)));
        over(&color, fill, in);
        Color rim = cyan;
        over(&rim, (Color){0, 150, 196}, smooth(0.3f, 0.72f, side));
        if (d < 0) over(&color, rim, 0.4f * expf(d / 5));
        over(&color, rim, STROKE(d, 4.6f - 1.6f * smooth(0.3f, 0.72f, side)));
        float ty = y - TITLE_Y;
        if (count && fabsf(x - half) < title_wide / 2 + TITLE_MARGIN) {
          const float away = title_letters_away(part->word, x - half + title_wide / 2, ty);
          const float border = 6;
          float out = fmaxf(away - border, 0);
          float full = 2 + 3 * smooth(0, 8, fminf(ty, LETTER_HIGH - ty));  // Fills the letters' holes.
          over(&color, glow, 0.85f * expf(-fmaxf(out - full, 0) / 2.2f) + 0.35f * expf(-out / 9));
          over(&color, edge, clamp01(0.5f + (border - away) * k));
          Color shine = BETWEEN(face, ty * 42 / LETTER_HIGH);
          over(&shine, (Color){232, 252, 254}, 0.55f * clamp01(1 + away / 2));
          over(&color, shine, clamp01(0.5f - away * k));
        }
      } else if (y > 790) {
        float in = UNDER(6), fade = 1 - 0.6f * smooth(0.6f, 1, side);
        over(&color, BETWEEN(arch, side), UNDER(5) * (1 - in));
        over(&color, blue, 0.85f * fade * STROKE(below(p[5], y), 2.6f));
        over(&color, blue, 0.85f * fade * STROKE(below(p[6], y), 2.6f));
        over(&color, line, in * STROKE(y - 882, 2.2f) * (1 - smooth(0.7f, 0.9f, side)));
        over(&color, line, in * STROKE(y - 945.5f, 2.2f) * (1 - smooth(0.75f, 1, side)));
      }
      put(c, px, py, color);
    }
  }
}

// Several threads take some lines each: on one, a window's worth of these pixels is several missed frames.
enum { PAINTERS = 6 };
typedef struct { const Part *part; int first; } Painter;
static void *paint_lines(void *of) { const Painter *p = of; paint(p->part, p->first, PAINTERS); return 0; }

static int paint_part(UiCanvas *c, const char *title, int only_title) {
  static const Curve curves[7] = {{122, 0.78f, 198}, {133, 0.93f, 212}, {137.5f, 1.1f, 240}, {96, 0.54f, 149}, {101, 0.62f, 156}, {805, 1.25f, -142}, {816, 1.05f, -171}};
  const float k = c->scale > 0 ? c->scale : 1, half = (float)c->width / k / 2;
  MenuWord word;
  const int count = title_letters_spell(title, &word);
  Point (*at)[7] = malloc((size_t)c->width * sizeof *at);
  if (!at || !c->pixels) { free(at); return 0; }
  for (int px = 0; px < c->width; px++) {
    float side = fabsf(((float)px + 0.5f) / k - half) / half;
    for (int i = 0; i < 7; i++) at[px][i] = curve_at(curves[i], side, half);
  }
  Part part = {c, &word, (const Point (*)[7])at, 0, 0, c->width, c->height};
  if (only_title) {
    const float reach = count ? (word.wide / 2 + TITLE_MARGIN) * k + 1 : 0, middle = (float)c->width / 2;
    part.left = (int)fmaxf(middle - reach, 0), part.right = (int)fminf(middle + reach, (float)c->width);
    part.bottom = (int)fminf(TITLE_END * k + 1, (float)c->height);
  }
  pthread_t threads[PAINTERS];
  Painter each[PAINTERS];
  int started[PAINTERS] = {0};
  for (int i = 0; i < PAINTERS; i++) {
    each[i] = (Painter){&part, i};
    started[i] = i && !pthread_create(&threads[i], 0, paint_lines, &each[i]);
    if (i && !started[i]) paint_lines(&each[i]);
  }
  paint_lines(&each[0]);
  for (int i = 1; i < PAINTERS; i++) if (started[i]) pthread_join(threads[i], 0);
  free(at);
  return !*title || count;
}

int menu_scenery(UiCanvas *c, const char *title) { return paint_part(c, title, 0); }
int menu_scenery_title(UiCanvas *c, const char *title) { return paint_part(c, title, 1); }
