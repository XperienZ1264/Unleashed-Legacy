// Pictures of the controllers (pad_pictures.h), drawn here from shapes: each pixel is
// coloured by how far it is from a shape's edge, which lets a controller's grips flow into
// its body and keeps every edge smooth.
#include <math.h>
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pad_icons.h"
#include "pad_pictures.h"

// Their size, and how many of the units they are drawn in go across.
// The panel shows them about 215 pixels high at 1080p, and twice that at 4K.
enum { PICTURE_WIDE = 1000, PICTURE_HIGH = 480, PICTURE_ACROSS = 100, MOST_SIDE = 4096 };

// What is being drawn: premultiplied colours, 0 to 1.
static float *paint;
static int wide, high;
static float scale, left_at, top_at;  // Pixels to a unit, and the units at the picture's corner.

typedef struct { float r, g, b, a; } Ink;
#define INK(hex) ((Ink){((hex) >> 16 & 255) / 255.0f, ((hex) >> 8 & 255) / 255.0f, ((hex) & 255) / 255.0f, 1})

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static Ink mix(Ink a, Ink b, float t) { return (Ink){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t}; }

// Lays ink over a pixel where `distance`, in the drawing's units, is inside the shape.
static void lay(int x, int y, float distance, Ink ink) {
  float alpha = clamp01(0.5f - distance * scale) * ink.a;
  if (alpha <= 0) return;
  float *at = paint + ((size_t)y * wide + x) * 4, color[4] = {ink.r, ink.g, ink.b, 1};
  for (int i = 0; i < 4; i++) at[i] = color[i] * alpha + at[i] * (1 - alpha);
}

// Goes over the pixels in and just around a box, so small shapes cost little.
static int near_first(float from, float corner, int most) { int at = (int)floorf((from - corner) * scale) - 2; return at < 0 ? 0 : at > most ? most : at; }
static int near_last(float to, float corner, int most) { int at = (int)ceilf((to - corner) * scale) + 2; return at < 0 ? 0 : at > most ? most : at; }
#define EACH_NEAR(px, py, x0, y0, x1, y1) \
  for (int iy = near_first(y0, top_at, high), end_y = near_last(y1, top_at, high); iy < end_y; iy++) \
    for (int ix = near_first(x0, left_at, wide), end_x = near_last(x1, left_at, wide); ix < end_x; ix++) \
      for (float px = left_at + ((float)ix + 0.5f) / scale, py = top_at + ((float)iy + 0.5f) / scale, once = 1; once; once = 0)
#define EACH_PIXEL(px, py) \
  for (int iy = 0; iy < high; iy++) for (int ix = 0; ix < wide; ix++) \
    for (float px = left_at + ((float)ix + 0.5f) / scale, py = top_at + ((float)iy + 0.5f) / scale, once = 1; once; once = 0)

// Distances to shapes, negative inside.
static float box_from(float x, float y, float half_x, float half_y, float round) {
  float dx = fabsf(x) - half_x + round, dy = fabsf(y) - half_y + round;
  float ox = fmaxf(dx, 0), oy = fmaxf(dy, 0);
  return sqrtf(ox * ox + oy * oy) + fminf(fmaxf(dx, dy), 0) - round;
}
static float limb_from(float x, float y, float x0, float y0, float x1, float y1, float r0, float r1) {
  float dx = x1 - x0, dy = y1 - y0, t = clamp01(((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy));
  return hypotf(x - x0 - t * dx, y - y0 - t * dy) - (r0 + (r1 - r0) * t);
}

static void disc(float x, float y, float r, Ink ink) { EACH_NEAR(px, py, x - r, y - r, x + r, y + r) lay(ix, iy, hypotf(px - x, py - y) - r, ink); }
static void ring(float x, float y, float r, float thick, Ink ink) { EACH_NEAR(px, py, x - r - thick, y - r - thick, x + r + thick, y + r + thick) lay(ix, iy, fabsf(hypotf(px - x, py - y) - r) - thick / 2, ink); }
static void box(float x, float y, float half_x, float half_y, float round, Ink ink) { EACH_NEAR(px, py, x - half_x, y - half_y, x + half_x, y + half_y) lay(ix, iy, box_from(px - x, py - y, half_x, half_y, round), ink); }
static void line(float x0, float y0, float x1, float y1, float thick, Ink ink) { EACH_NEAR(px, py, fminf(x0, x1) - thick, fminf(y0, y1) - thick, fmaxf(x0, x1) + thick, fmaxf(y0, y1) + thick) lay(ix, iy, limb_from(px, py, x0, y0, x1, y1, thick / 2, thick / 2), ink); }

// A controller's outline: a smooth curve through the points of its right half, from the top
// of its middle round to the bottom of it, and the same mirrored.
typedef struct { float x, y; } Point;
enum { MOST_POINTS = 24, STEPS = 6 };
static Point curve[2 * MOST_POINTS * STEPS];
static int curve_points;

static void trace(const Point *points, int count, int mirrored) {
  Point around[2 * MOST_POINTS];
  int total = count;
  memcpy(around, points, sizeof *points * (size_t)count);
  // The first and last lie on the middle, so they aren't repeated.
  for (int i = count - 2; mirrored && i > 0; i--) around[total++] = (Point){-points[i].x, points[i].y};
  curve_points = 0;
  for (int i = 0; i < total; i++) {
    Point a = around[(i + total - 1) % total], b = around[i], c = around[(i + 1) % total], d = around[(i + 2) % total];
    for (int k = 0; k < STEPS; k++) {  // Catmull and Rom's curve.
      float t = (float)k / STEPS, t2 = t * t, t3 = t2 * t;
      curve[curve_points++] = (Point){
        0.5f * (2 * b.x + (c.x - a.x) * t + (2 * a.x - 5 * b.x + 4 * c.x - d.x) * t2 + (3 * b.x - a.x - 3 * c.x + d.x) * t3),
        0.5f * (2 * b.y + (c.y - a.y) * t + (2 * a.y - 5 * b.y + 4 * c.y - d.y) * t2 + (3 * b.y - a.y - 3 * c.y + d.y) * t3)};
    }
  }
}

static float curve_from(float x, float y) {
  float nearest = 1e9f;
  int inside = 0;
  for (int i = 0, j = curve_points - 1; i < curve_points; j = i++) {
    Point a = curve[j], b = curve[i];
    float dx = b.x - a.x, dy = b.y - a.y, length = dx * dx + dy * dy, t = length > 0 ? clamp01(((x - a.x) * dx + (y - a.y) * dy) / length) : 0;
    float ox = x - a.x - t * dx, oy = y - a.y - t * dy;
    nearest = fminf(nearest, ox * ox + oy * oy);
    if ((a.y > y) != (b.y > y) && x < a.x + (y - a.y) / dy * dx) inside = !inside;
  }
  return inside ? -sqrtf(nearest) : sqrtf(nearest);
}

// How far each pixel is from the curve. Measured at every other one of the right half, since
// distances change smoothly and both halves are the same.
enum { MOST_PIXELS = PICTURE_WIDE * PICTURE_HIGH };
static void measure(float *field) {
  int columns = wide / 4 + 2, rows = high / 2 + 2;
  float *coarse = malloc(sizeof *coarse * (size_t)columns * rows);
  for (int i = 0; i < rows * columns && coarse; i++) coarse[i] = curve_from((float)(i % columns * 2) / scale, top_at + (float)(i / columns * 2) / scale);
  for (int iy = 0; iy < high; iy++) {
    for (int ix = 0; ix < wide; ix++) {
      float x = fabsf((float)ix + 0.5f - (float)wide / 2) / 2, y = ((float)iy + 0.5f) / 2;
      int column = (int)x, row = (int)y;
      const float *at = coarse + row * columns + column;
      x -= (float)column, y -= (float)row;
      field[iy * wide + ix] = coarse ? (at[0] * (1 - x) + at[1] * x) * (1 - y) + (at[columns] * (1 - x) + at[columns + 1] * x) * y : 1e9f;
    }
  }
  free(coarse);
}
static float whole[MOST_PIXELS], part[MOST_PIXELS];  // Inside a controller's outline, and inside one of its pieces.

// The Wii's own pictures: flat colours, a thick grey outline, thinner grey lines inside, and a
// little shade along the bottom edge.
static const float OUTLINE = 6.5f;
static float below_edge(int ix, int iy) {  // Negative in the strip along the bottom edge.
  int down = iy + (int)lrintf(9 * scale);
  return down < high ? -whole[down * wide + ix] : -1e9f;
}
static void filled(Ink fill, Ink shade, Ink edge) {
  measure(whole);
  EACH_PIXEL(px, py) {
    float *distance = &whole[iy * wide + ix];
    lay(ix, iy, *distance - OUTLINE / 2, edge);
    *distance += OUTLINE / 2;
    lay(ix, iy, *distance, fill);
  }
  EACH_PIXEL(px, py) lay(ix, iy, fmaxf(whole[iy * wide + ix], below_edge(ix, iy)), shade);
}
#define TRACE(mirrored, ...) do { static const Point points[] = {__VA_ARGS__}; trace(points, sizeof points / sizeof points[0], mirrored); } while (0)

// The photographs' units: how many are as high as the picture, and the one at its top.
static void frame(float top, float bottom) {
  scale = (float)high / (bottom - top);
  top_at = top, left_at = -(float)wide / scale / 2;
}

static const float around[4][2] = {{0, 1}, {1, 0}, {-1, 0}, {0, -1}};  // Bottom, right, left, top.

static void stick(float x, float y, float r, Ink base, Ink edge, Ink top) {
  disc(x, y, r + 2.5f, edge);
  disc(x, y, r, base);
  disc(x, y, r * 0.76f, edge);
  disc(x, y, r * 0.66f, top);
  disc(x, y + 1, r * 0.44f, mix(top, edge, 0.35f));
}

static void cross(float x, float y, float half, float arm, Ink ink) {
  box(x, y, half, arm, 2, ink);
  box(x, y, arm, half, 2, ink);
}

// A letter in lines, inside a square from -1 to 1.
static void letter(char which, float x, float y, float half, float thick, Ink ink) {
  static const struct { char letter; int count; float lines[5][4]; } letters[] = {
    {'A', 3, {{-0.75f, 1, 0, -1}, {0, -1, 0.75f, 1}, {-0.45f, 0.4f, 0.45f, 0.4f}}},
    {'B', 4, {{-0.65f, -1, -0.65f, 1}, {-0.65f, -1, 0.35f, -1}, {-0.65f, -0.05f, 0.4f, -0.05f}, {-0.65f, 1, 0.4f, 1}}},
    {'X', 2, {{-0.7f, -1, 0.7f, 1}, {0.7f, -1, -0.7f, 1}}},
    {'Y', 3, {{-0.75f, -1, 0, 0.05f}, {0.75f, -1, 0, 0.05f}, {0, 0.05f, 0, 1}}},
  };
  for (size_t i = 0; i < sizeof letters / sizeof letters[0]; i++) {
    if (letters[i].letter != which) continue;
    for (int k = 0; k < letters[i].count; k++) {
      const float *at = letters[i].lines[k];
      line(x + at[0] * half, y + at[1] * half, x + at[2] * half, y + at[3] * half, thick, ink);
    }
    if (which == 'B') {
      // Its two round sides.
      EACH_PIXEL(px, py) {
        float upper = fmaxf(fabsf(hypotf(px - x - 0.35f * half, py - y + 0.52f * half) - 0.48f * half) - thick / 2, x + 0.35f * half - px);
        float lower = fmaxf(fabsf(hypotf(px - x - 0.4f * half, py - y - 0.48f * half) - 0.52f * half) - thick / 2, x + 0.4f * half - px);
        lay(ix, iy, fminf(upper, lower), ink);
      }
    }
  }
}

// The Xbox Series controller, in white.
static void draw_xbox(void) {
  const Ink edge = INK(0x4c5050), white = INK(0xffffff), shade = INK(0xc4c6c6), black = INK(0x1e2022), dark = INK(0x3a3d3f), soft = INK(0x5c6062);
  frame(-26, 303);
  for (int side = -1; side <= 1; side += 2) {
    box((float)side * 95, 8, 40, 14, 11, edge);
    box((float)side * 95, 8, 34, 8, 6, INK(0xa8abab));
  }
  TRACE(1, {0, 6}, {45, 5}, {78, 4}, {106, 8}, {130, 25}, {151, 57}, {168, 102}, {183, 155}, {193, 205}, {196, 240}, {190, 266}, {176, 280}, {160, 278}, {143, 261}, {121, 236}, {100, 221}, {74, 213}, {0, 211});
  filled(white, shade, edge);
  stick(-109, 76, 28, dark, black, soft);
  stick(62, 141, 28, dark, black, soft);
  disc(-56, 146, 33, edge);
  disc(-56, 146, 30, INK(0xb4b8b8));
  cross(-56, 146, 25, 9, black);
  disc(0, 34, 18.5f, edge);
  disc(0, 34, 15.5f, white);
  line(-8.5f, 25, 8.5f, 45, 4, edge), line(8.5f, 25, -8.5f, 45, 4, edge);
  for (int side = -1; side <= 1; side += 2) disc((float)side * 33, 76, 9, edge), disc((float)side * 33, 76, 6.5f, INK(0xd8dada));
  box(0, 101, 11, 7, 6, edge), box(0, 101, 8.5f, 4.5f, 4, INK(0xd8dada));
  static const struct { char letter; uint32_t color; } faces[] = {{'A', 0x46c83c}, {'B', 0xf03c32}, {'X', 0x3c96ff}, {'Y', 0xffc81e}};
  for (int i = 0; i < 4; i++) {
    float x = 105 + around[i][0] * 28, y = 76 + around[i][1] * 28;
    disc(x, y, 15.5f, black);
    letter(faces[i].letter, x, y, 7.6f, 3.6f, INK(faces[i].color));
  }
}

// Nintendo's Pro Controller: charcoal, its grips a shade apart.
static void draw_switch(void) {
  const Ink edge = INK(0x1c1e20), body = INK(0x55585a), shade = INK(0x3c3f41), thin = INK(0x2c2f31), grip = INK(0x6c7072), black = INK(0x1e2022), light = INK(0xe6e8e8);
  frame(-26, 303);
  for (int side = -1; side <= 1; side += 2) {
    box((float)side * 96, 10, 46, 15, 12, edge);
    box((float)side * 96, 10, 40, 9, 7, INK(0x7c8082));
  }
  TRACE(1, {0, 8}, {50, 7}, {92, 8}, {122, 16}, {146, 40}, {164, 78}, {178, 128}, {189, 178}, {196, 228}, {193, 258}, {178, 277}, {158, 278}, {143, 261}, {130, 230}, {117, 200}, {102, 184}, {80, 178}, {0, 177});
  filled(body, shade, edge);
  // The grips, below a slanting seam.
  EACH_PIXEL(px, py) {
    float x = fabsf(px), seam = (x - 166) * 0.857f + (py - 86) * 0.515f;  // Across the line from 166, 86 to 114, 172.
    float out = whole[iy * wide + ix];
    if (out > 1) continue;
    float below = fmaxf(-seam, 100 - x);
    lay(ix, iy, fmaxf(out, below), grip);
    lay(ix, iy, fmaxf(out, fabsf(seam) - 1.5f + (x < 100 ? 9 : 0)), thin);
  }
  stick(-110, 67, 28, INK(0x7c8082), black, INK(0x404345));
  stick(57, 122, 28, INK(0x7c8082), black, INK(0x404345));
  cross(-57, 122, 31, 12.5f, black);
  cross(-57, 122, 28, 9.5f, INK(0x3a3d3f));
  static const char faces[] = {'B', 'A', 'Y', 'X'};
  for (int i = 0; i < 4; i++) {
    float x = 105 + around[i][0] * 29, y = 67 + around[i][1] * 29;
    disc(x, y, 15.5f, black);
    disc(x, y, 13, INK(0x3a3d3f));
    letter(faces[i], x, y, 6.6f, 2.7f, light);
  }
  for (int side = -1; side <= 1; side += 2) disc((float)side * 48, 40, 9.5f, black), line((float)side * 48 - 5, 40, (float)side * 48 + 5, 40, 2.6f, light);
  line(48, 35, 48, 45, 2.6f, light);
  box(-29, 68, 8.5f, 8.5f, 2.5f, black);
  ring(-29, 68, 3.6f, 2.2f, light);
  disc(29, 68, 10.5f, light);
  disc(29, 68, 8, black);
  line(24.5f, 68, 29, 63.5f, 2.2f, light), line(29, 63.5f, 33.5f, 68, 2.2f, light), box(29, 70, 2.8f, 2.4f, 0.4f, light);
}

// The PlayStation 5's DualSense: white shells over a black middle that runs down the grips.
static void draw_playstation(void) {
  const Ink edge = INK(0x4c5050), white = INK(0xffffff), shade = INK(0xc4c6c6), thin = INK(0x8c9090), black = INK(0x2a2c2e), button = INK(0xe4e6e6), sign = INK(0x7c8082);
  frame(-29, 325);
  for (int side = -1; side <= 1; side += 2) {
    box((float)side * 140, 6, 32, 15, 12, edge);
    box((float)side * 140, 6, 26, 9, 7, INK(0x6c7072));
  }
  static const Point body[] = {{0, 2}, {60, 1}, {110, 0}, {148, 3}, {180, 25}, {203, 65}, {219, 115}, {230, 170}, {236, 225}, {232, 262}, {212, 290}, {184, 301}, {164, 297}, {151, 266}, {138, 228}, {126, 188}, {108, 170}, {80, 166}, {0, 166}};
  trace(body, sizeof body / sizeof body[0], 1);
  filled(black, INK(0x18191a), edge);
  // A shell each side: the outline's own shape as far as the black.
  TRACE(0, {84, -40}, {82, 10}, {78, 44}, {90, 60}, {108, 74}, {128, 104}, {146, 140}, {164, 185}, {176, 230}, {182, 270}, {180, 330}, {300, 330}, {300, -40});
  measure(part);
  EACH_PIXEL(px, py) {
    float shell = part[iy * wide + ix], out = whole[iy * wide + ix];
    lay(ix, iy, fmaxf(out, shell - 2.5f), thin);
    lay(ix, iy, fmaxf(out, shell), white);
    lay(ix, iy, fmaxf(fmaxf(out, shell), below_edge(ix, iy)), shade);
  }
  TRACE(1, {0, -40}, {76, -40}, {75, 10}, {71, 38}, {60, 50}, {40, 53}, {0, 54});
  measure(part);
  EACH_PIXEL(px, py) {
    float pad = part[iy * wide + ix], out = whole[iy * wide + ix];
    lay(ix, iy, fmaxf(out, pad - 2.5f), thin);
    lay(ix, iy, fmaxf(out, pad), INK(0xf4f5f5));
  }
  stick(-75, 88, 29, INK(0x5c6062), INK(0x101112), INK(0x4a4d50));
  stick(75, 88, 29, INK(0x5c6062), INK(0x101112), INK(0x4a4d50));
  for (int i = 0; i < 4; i++) {
    float x = -143 + around[i][0] * 21, y = 56 + around[i][1] * 21;
    int upright = around[i][0] == 0;
    box(x, y, upright ? 10.5f : 13.5f, upright ? 13.5f : 10.5f, 4, sign);
    box(x, y, upright ? 8 : 11, upright ? 11 : 8, 3, button);
    disc(143 + around[i][0] * 27, 56 + around[i][1] * 27, 15.5f, sign);
    disc(143 + around[i][0] * 27, 56 + around[i][1] * 27, 13, button);
  }
  const float thick = 2.8f;
  letter('X', 143, 83, 6, thick, sign);
  ring(170, 56, 6.4f, thick, sign);
  for (int i = 0; i < 4; i++) {
    static const float corner[5][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, 1}, {-1, -1}};
    line(116 + corner[i][0] * 5.6f, 56 + corner[i][1] * 5.6f, 116 + corner[i + 1][0] * 5.6f, 56 + corner[i + 1][1] * 5.6f, thick, sign);
  }
  line(143, 21.5f, 136, 33, thick, sign), line(143, 21.5f, 150, 33, thick, sign), line(136, 33, 150, 33, thick, sign);
  for (int side = -1; side <= 1; side += 2) box((float)side * 99, 22, 4, 8, 4, sign);
  // The PlayStation button and the one that mutes.
  box(0, 100, 11, 7, 5, INK(0x7c8082));
  box(0, 124, 8, 2.6f, 2.5f, INK(0x7c8082));
}

// The PlayStation 4's DualShock 4, black.
static void draw_ps4(void) {
  const Ink edge = INK(0x1a1c1e), body = INK(0x3a3d41), shade = INK(0x282a2d), thin = INK(0x1a1c1e), key = INK(0x5a5e63), light = INK(0x9a9ea2);
  frame(-19, 306);
  for (int side = -1; side <= 1; side += 2) {
    box((float)side * 137, 8, 30, 11, 9, edge);
    box((float)side * 137, 8, 24, 6, 5, INK(0x6c7072));
  }
  TRACE(1, {0, 15}, {74, 15}, {108, 15}, {140, 12}, {172, 16}, {190, 48}, {206, 104}, {219, 165}, {227, 222}, {220, 262}, {198, 283}, {172, 283}, {150, 264}, {133, 228}, {118, 194}, {98, 186}, {60, 185}, {0, 185});
  filled(body, shade, edge);
  box(0, 56, 77, 43, 8, thin), box(0, 56, 73, 39, 6, INK(0x4a4d52)), box(0, 27, 62, 1.8f, 1.8f, INK(0x8ab4f0));
  for (int side = -1; side <= 1; side += 2) {
    disc((float)side * 142, 86, 53, thin), disc((float)side * 142, 86, 50.5f, body);
    box((float)side * 93, 41, 6.5f, 12.5f, 6.5f, thin), box((float)side * 93, 41, 4.5f, 10.5f, 4.5f, key);
    disc((float)side * 73, 149, 42, thin), disc((float)side * 73, 149, 39.5f, body);
    stick((float)side * 73, 149, 27, key, thin, INK(0x4a4d52));
  }
  for (int i = 0; i < 4; i++) {
    float x = -142 + around[i][0] * 24, y = 86 + around[i][1] * 24;
    int upright = around[i][0] == 0;
    box(x, y, upright ? 12 : 15, upright ? 15 : 12, 4, thin);
    box(x, y, upright ? 9.5f : 12.5f, upright ? 12.5f : 9.5f, 3, key);
    disc(142 + around[i][0] * 33, 86 + around[i][1] * 33, 16, thin);
    disc(142 + around[i][0] * 33, 86 + around[i][1] * 33, 13.5f, key);
  }
  const float thick = 3;
  letter('X', 142, 119, 6.6f, thick, INK(0x86b0f4));
  ring(175, 86, 7, thick, INK(0xf46a72));
  EACH_PIXEL(px, py) lay(ix, iy, fabsf(box_from(px - 109, py - 86, 6.2f, 6.2f, 0.5f)) - thick / 2, INK(0xe49cd8));
  const Ink green = INK(0x4cd4b4);
  line(142, 45.5f, 134.5f, 58, thick, green), line(142, 45.5f, 149.5f, 58, thick, green), line(134.5f, 58, 149.5f, 58, thick, green);
  disc(0, 151, 12, thin), disc(0, 151, 9.5f, light);
}

// The Wii's Classic Controller, white.
static void draw_wii(void) {
  const Ink edge = INK(0x4a525e), white = INK(0xf8f9fb), shade = INK(0xd8dde4), thin = INK(0x5c6470), soft = INK(0xe6eaef), sign = INK(0x78818e), hole = INK(0xa4acb8);
  frame(-14, 306);
  for (int side = -1; side <= 1; side += 2) {
    box((float)side * 128, 16, 38, 12, 9, edge), box((float)side * 128, 16, 34, 8, 6, soft);
    box((float)side * 54, 17, 15, 9, 5, edge), box((float)side * 54, 17, 11.5f, 5.5f, 3, soft);
  }
  box(0, 5, 7, 20, 2, edge), box(0, 5, 4, 20, 1, soft);
  TRACE(1, {0, 25}, {55, 21}, {105, 18}, {145, 25}, {180, 47}, {204, 82}, {213, 122}, {205, 165}, {183, 200}, {150, 222}, {110, 229}, {60, 226}, {0, 222});
  filled(white, shade, edge);
  box(-132, 102, 13, 38, 5, thin), box(-132, 102, 38, 13, 5, thin), box(-132, 102, 10.5f, 35.5f, 3, soft), box(-132, 102, 35.5f, 10.5f, 3, soft);
  for (int side = -1; side <= 1; side += 2) {
    line(-132, 102 + (float)side * 14, -132, 102 + (float)side * 27, 3, sign), line(-132 + (float)side * 14, 102, -132 + (float)side * 27, 102, 3, sign);
    disc((float)side * 66, 171, 34, thin), disc((float)side * 66, 171, 31.5f, hole), disc((float)side * 66, 171, 24.5f, thin), disc((float)side * 66, 171, 22, white);
    ring((float)side * 66, 171, 16, 2, INK(0xb8bfca));
    disc((float)side * 33, 102, 10.5f, thin), disc((float)side * 33, 102, 8.5f, white);
    line((float)side * 33 - 4.5f, 102, (float)side * 33 + 4.5f, 102, 2, sign);
  }
  line(33, 97.5f, 33, 106.5f, 2, sign);
  disc(0, 102, 10.5f, thin), disc(0, 102, 8.5f, INK(0x54b4e4));
  for (int i = 0; i < 4; i++) {
    static const char names[] = "XYAB";
    static const float at[4][2] = {{132, 70}, {93, 102}, {171, 102}, {132, 135}};
    disc(at[i][0], at[i][1], 17, thin), disc(at[i][0], at[i][1], 14.5f, i < 2 ? white : INK(0xc8ced7));
    letter(names[i], at[i][0], at[i][1], 6, 2.4f, sign);
  }
}

static void draw_keyboard(void) {
  const Ink edge = INK(0x0a2028), light = INK(0xf6fafc), key = INK(0x36424a), used = INK(0x35b9c9);
  // The keyboard, its keys in four rows and a space bar; the ones that move Sonic stand out.
  box(39, 25, 33.9f, 15.4f, 3.4f, edge);
  EACH_PIXEL(px, py) lay(ix, iy, box_from(px - 39, py - 25, 33, 14.5f, 2.6f), mix(light, INK(0xb4c4ce), clamp01((py - 10) / 30)));
  for (int row = 0; row < 4; row++) {
    for (int column = 0; column < 12; column++) {
      int moves = (row == 1 && column == 2) || (row == 2 && column >= 1 && column <= 3);
      float x = 10.2f + (float)column * 5.2f + (row == 1 ? 0.3f : 0);
      box(x, 14.4f + (float)row * 5.2f, 2.1f, 2.1f, 0.7f, moves ? used : key);
    }
  }
  box(12.8f, 35.2f, 4.7f, 2.1f, 0.7f, key);
  box(39, 35.2f, 20, 2.1f, 0.7f, key);
  box(64.8f, 35.2f, 4.7f, 2.1f, 0.7f, key);
  // The mouse, its cable away to the top.
  line(86, 12, 86, 3, 1.4f, INK(0x9fb0ba));
  box(86, 26, 9.4f, 15.4f, 9.2f, edge);
  EACH_PIXEL(px, py) lay(ix, iy, box_from(px - 86, py - 26, 8.5f, 14.5f, 8.4f), mix(light, INK(0xb4c4ce), clamp01((py - 10) / 32)));
  line(78, 24.4f, 94, 24.4f, 0.7f, INK(0x8d9ca6));
  line(86, 12, 86, 24.4f, 0.7f, INK(0x8d9ca6));
  box(86, 18.4f, 1.5f, 3.2f, 1.5f, used);
}

static uint8_t *draw_picture(int style) {
  wide = PICTURE_WIDE, high = PICTURE_HIGH;
  scale = (float)wide / PICTURE_ACROSS, left_at = top_at = 0;
  paint = calloc((size_t)wide * high * 4, sizeof *paint);
  uint8_t *rgba = malloc((size_t)wide * high * 4);
  if (paint && rgba) {
    if (style == PAD_ICONS_SWITCH) draw_switch();
    else if (style == PAD_ICONS_PLAYSTATION) draw_playstation();
    else if (style == PAD_ICONS_PS4) draw_ps4();
    else if (style == PAD_ICONS_WII) draw_wii();
    else if (style == PAD_ICONS_KEYBOARD) draw_keyboard();
    else draw_xbox();
    for (size_t i = 0; i < (size_t)wide * high; i++) {
      float alpha = paint[i * 4 + 3];
      for (int c = 0; c < 3; c++) rgba[i * 4 + c] = alpha > 0 ? (uint8_t)lrintf(255 * clamp01(paint[i * 4 + c] / alpha)) : 0;
      rgba[i * 4 + 3] = (uint8_t)lrintf(255 * clamp01(alpha));
    }
  } else free(rgba), rgba = 0;
  free(paint);
  return rgba;
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static struct { uint8_t *pixels; int width, height; } made[PAD_ICONS_SETS];

// Keeps the part of a picture that has something in it, so each is as large as the panel lets it be.
static void trim(uint8_t *pixels, int *width, int *height) {
  int left = *width, right = -1, top = *height, bottom = -1;
  for (int y = 0; y < *height; y++) {
    for (int x = 0; x < *width; x++) {
      if (pixels[((size_t)y * *width + x) * 4 + 3] < 8) continue;
      if (x < left) left = x;
      if (x > right) right = x;
      if (y < top) top = y;
      bottom = y;
    }
  }
  if (right < 0) return;
  int w = right - left + 1, h = bottom - top + 1;
  for (int y = 0; y < h; y++) memmove(pixels + (size_t)y * w * 4, pixels + ((size_t)(y + top) * *width + left) * 4, (size_t)w * 4);
  *width = w, *height = h;
}

// The player's own pictures of the controllers, when there are any (recomp/tools/pad_pictures_cut.py
// writes iconos-mandos.bin). One that isn't there is drawn.
static void load_pictures(void) {
  char path[1024], magic[8];
  pad_icons_file("iconos-mandos.bin", "WII_RECOMP_PAD_PICTURES", path, sizeof path);
  FILE *file = fopen(path, "rb");
  if (!file) return;
  uint32_t count = 0, head[3], loaded = 0;
  if (fread(magic, 1, 8, file) == 8 && !memcmp(magic, "PADPICS1", 8) && fread(&count, 4, 1, file) == 1) {
    while (count-- && fread(head, 4, 3, file) == 3 && head[0] < PAD_ICONS_SETS && head[1] && head[2] && head[1] <= MOST_SIDE && head[2] <= MOST_SIDE
           && !made[head[0]].pixels) {
      size_t bytes = (size_t)head[1] * head[2] * 4;
      uint8_t *pixels = malloc(bytes);
      if (!pixels || fread(pixels, 1, bytes, file) != bytes) { free(pixels); break; }
      made[head[0]].pixels = pixels, made[head[0]].width = (int)head[1], made[head[0]].height = (int)head[2];
      trim(pixels, &made[head[0]].width, &made[head[0]].height);
      loaded++;
    }
  }
  fclose(file);
  fprintf(stderr, "pad pictures: %u controllers from %s\n", loaded, path);
}

const uint8_t *pad_pictures_of(int style, int *width, int *height) {
  if (style < 0 || style >= PAD_ICONS_SETS) return 0;
  pthread_mutex_lock(&lock);
  static int looked;
  if (!looked) looked = 1, load_pictures();
  if (!made[style].pixels && (made[style].pixels = draw_picture(style))) {
    made[style].width = PICTURE_WIDE, made[style].height = PICTURE_HIGH;
    trim(made[style].pixels, &made[style].width, &made[style].height);
  }
  const uint8_t *picture = made[style].pixels;
  *width = made[style].width, *height = made[style].height;
  pthread_mutex_unlock(&lock);
  return picture;
}
