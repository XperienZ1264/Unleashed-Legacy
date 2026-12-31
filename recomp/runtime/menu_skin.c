// The world map, its list of stages and the file select's frame, designed anew (menu_skin.h).
//
// The game goes on drawing these screens itself, a rectangle for each piece, in units of a screen
// 640 by 480. Here each piece is known by the sheet it is cut from and where in it. The frames,
// panels and arrows aren't drawn: the port's own go in their place, in the same order, so the game's
// words, flags and pictures still go over them, and what can be pressed stays where it was. The port's
// are drawn once, at the window's size, and kept as textures (Sprite); a frame only lays them down,
// which is how they can move all the time.
//
// The look is that of the port's file select and options: the game's own blues and curves.
#include <math.h>
#include <pthread.h>
#include <stdlib.h>
#include <string.h>

#include "badges.h"
#include "cpu.h"
#include "gx_backend.h"
#include "map_art.h"
#include "map_screens.h"
#include "pause_menu.h"
#include "title_letters.h"
#include "menu_skin.h"
#include "options_menu.h"
#include "options_words.h"
#include "save_select.h"
#include "sharp_menus.h"
#include "timeline.h"
#include "ui_canvas.h"
#include "video_menu.h"

enum { FLAT = 0x1026, BP_BLEND_MODE = 0x41, BP_IMAGE = 0x88, BP_ADDRESS = 0x94, CORNERS = 4, WORDS = 2, PHOTOGRAPHS = 9 };  // The formats of the letters' sheets and of the places'.

// The sheets, by what they hold. The same in every language but the ones with the screens' titles.
enum { OTHER, ARCS_ABOVE, ARCS_ABOVE_PIECES, ARCS_BELOW, BOTTOM_BAR, BALLOON, PANEL_FILL, PANEL_LINE, COUNTER, ICON_HEADS, ICON_SUN, ICON_MOON, LIST, ARROWS, TITLES_DAY, TITLES_NIGHT, TITLE_EXTRAS, TITLE_STATE, NAMES, FLAG_SHINE, FLAGS };  // From FLAGS on, one for each country's.
static const struct { uint64_t hash; int kind; } sheets[] = {
  {0xb47de0d8fb73c943ull, ARCS_ABOVE}, {0x28c3333656cddf1eull, ARCS_ABOVE_PIECES}, {0xdf9cf3c8b8960736ull, ARCS_ABOVE_PIECES}, {0xbe35fea3a2c67546ull, ARCS_BELOW},
  {0xd1297f1dfec22071ull, BOTTOM_BAR}, {0xe3006148c7b287deull, BALLOON}, {0xb1e245f03569b3dbull, PANEL_FILL}, {0x97b06f4ce0c1dacaull, PANEL_LINE},
  {0xd761489fb506a0b1ull, COUNTER}, {0xc36c67736e16ce6eull, ICON_HEADS}, {0x61589f4e19809651ull, ICON_SUN}, {0xebad1bd39093e156ull, ICON_MOON},
  {0x0e58e0c26273ee2full, NAMES}, {0x58198bfee85533dcull, NAMES}, {0xbd5fc00f8d3cec67ull, FLAG_SHINE},
  {0xf124ef2b070ae015ull, FLAGS + ART_APOTOS}, {0x909ccd548ef463a0ull, FLAGS + ART_MAZURI}, {0x86228fefdfcd4853ull, FLAGS + ART_ADABAT}, {0x9456cedb98bb0d2cull, FLAGS + ART_SPAGONIA},
  {0x8f3cb90bf2ef32a9ull, FLAGS + ART_CHUN_NAN}, {0x7231e23b861892a3ull, FLAGS + ART_SHAMAR}, {0x53718f25bd8a5f81ull, FLAGS + ART_HOLOSKA}, {0x9aac990106823bb3ull, FLAGS + ART_EGGMANLAND},
  {0x4eafc543e643f1e6ull, LIST}, {0xb4c8a9de097e6331ull, ARROWS},
  {0xace0a14eb2ef337aull, TITLES_DAY}, {0x344e16b6f9b577c6ull, TITLES_DAY}, {0x9f42156343f210f0ull, TITLES_DAY}, {0xaaf8b18d13e13010ull, TITLES_DAY},
  {0x21ac6c5dddcf39beull, TITLES_DAY}, {0x122a54a8a18dc4daull, TITLES_DAY}, {0x44fb3b9cb482817cull, TITLES_DAY},
  {0x9689af6930789c6dull, TITLES_NIGHT}, {0xddcc249cb1b78ff0ull, TITLES_NIGHT}, {0x935b4e059574f97dull, TITLES_NIGHT}, {0x8ad2e1a934e49323ull, TITLES_NIGHT},
  {0x75427e7910e10e4dull, TITLES_NIGHT}, {0xb301b1725108edb3ull, TITLES_NIGHT}, {0x22aaa858e070e138ull, TITLES_NIGHT},
  {0xab3530d1e3211505ull, TITLE_EXTRAS}, {0x5668d80165066d70ull, TITLE_EXTRAS}, {0xf262ca61906cb355ull, TITLE_EXTRAS}, {0xed869ad4710e904dull, TITLE_EXTRAS},
  {0x91a1449c9d6e5a95ull, TITLE_STATE}, {0xf85bc268e28e583dull, TITLE_STATE}, {0x0da58ae8de176fb7ull, TITLE_STATE}, {0xed8ed962eee17494ull, TITLE_STATE},
  {0xc19ead901457a464ull, TITLE_STATE}, {0x974467b6c0f3f968ull, TITLE_STATE}};

typedef struct { float left, top, right, bottom; } Box;

// ---- The port's pieces, in units of which the picture is 1024 high.
enum { HEADER, FOOTER, HEADER_NIGHT, FOOTER_NIGHT, GLOW, STREAK, PLATE, LABEL, LABEL_CHOSEN, HALO, TAIL, TAIL_CHOSEN, PANEL, ROW, ROW_CHOSEN, BAND, PILL, TRACK, THUMB, CHEVRON, SMALL_CHEVRON, RING_TICKS, RING_ARCS, MARKER, LOCK, FLAG, PLACE = FLAG + ART_COUNTRIES, NAME = PLACE + 6, TITLE = NAME + ART_COUNTRIES, ICONS = TITLE + 26, SPRITES = ICONS + 2 + 2 * BADGE_TURNS };
enum { TOWN, STAGES, GATE, PLACES };  // From PLACE on, and then as the chosen one.
typedef struct { GxTexture *texture; int wide, high, language; float w, h; } Sprite;
static Sprite sprites[SPRITES];
static float across = 1820.4f;   // The picture's width in those units,
static float unit_x = 2.844f, unit_y = 1024.0f / 480;  // and how many of them one of the game's is.
static float scale;              // Pixels to one of them.

typedef struct { float r, g, b, a; } Color;
static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }
static float smooth(float from, float to, float v) { v = clamp01((v - from) / (to - from)); return v * v * (3 - 2 * v); }
static float ease(float t) { t = 1 - clamp01(t); return 1 - t * t * t; }
static void over(Color *to, Color c, float much) {
  much = clamp01(much) * c.a;
  to->r = c.r * much + to->r * (1 - much), to->g = c.g * much + to->g * (1 - much), to->b = c.b * much + to->b * (1 - much), to->a = much + to->a * (1 - much);
}
static void put(UiCanvas *c, int x, int y, Color p) {  // Its colors are already by their alpha.
  static const uint8_t pattern[16] = {0, 8, 2, 10, 12, 4, 14, 6, 3, 11, 1, 9, 15, 7, 13, 5};  // Hides the steps of dark shades.
  float add = ((float)pattern[(y & 3) * 4 + (x & 3)] + 0.5f) / 16;
  uint8_t *o = c->pixels + ((size_t)y * c->width + x) * 4;
  o[3] = (uint8_t)fminf(p.a * 255 + 0.5f, 255);
  o[0] = (uint8_t)fminf(fminf(p.r + add * (p.a > 0), 255), o[3]), o[1] = (uint8_t)fminf(fminf(p.g + add * (p.a > 0), 255), o[3]), o[2] = (uint8_t)fminf(fminf(p.b + add * (p.a > 0), 255), o[3]);
}
typedef struct { float at; Color color; } Stop;
static Color among(const Stop *s, int count, float at) {
  if (at <= s[0].at) return s[0].color;
  for (int i = 1; i < count; i++) if (at <= s[i].at) {
    float t = (at - s[i - 1].at) / (s[i].at - s[i - 1].at);
    Color a = s[i - 1].color, b = s[i].color;
    return (Color){a.r + (b.r - a.r) * t, a.g + (b.g - a.g) * t, a.b + (b.b - a.b) * t, a.a + (b.a - a.a) * t};
  }
  return s[count - 1].color;
}
#define AMONG(stops, at) among(stops, sizeof stops / sizeof *stops, at)

// The curves of the frame: how far down one is at `side`, 0 in the middle of the picture and 1 at its sides.
typedef struct { float middle, drop; } Curve;
static const Curve dome = {142, -150}, ring_in = {151, -112}, ring_out = {161, -86}, sheen = {112, -196}, arch_out = {782, 108}, arch_in = {806, 178};
static float curve_y(Curve c, float side) { return c.middle + c.drop * side * side; }
static float below(Curve c, float side, float y) {
  float slope = 2 * c.drop * side / (across / 2);
  return (y - curve_y(c, side)) / sqrtf(1 + slope * slope);
}
#define COVER(d) clamp01(0.5f + (d) * scale)
#define STROKE(d, thick) clamp01(0.5f + ((thick) / 2 - fabsf(d)) * scale)

static const Color RIM = {0x74, 0xd6, 0xff, 1}, WHITE = {255, 255, 255, 1};

static void paint_header(UiCanvas *c, int first, int step) {
  static const Stop inside[] = {{0, {0x18, 0x90, 0xf4, 0.97f}}, {8, {0x0c, 0x70, 0xdc, 0.96f}}, {34, {0x06, 0x48, 0xa8, 0.95f}}, {70, {0x04, 0x2c, 0x78, 0.94f}}, {130, {0x02, 0x16, 0x4a, 0.94f}}};
  for (int py = first; py < c->height; py += step) for (int px = 0; px < (c->width + 1) / 2; px++) {
    float x = ((float)px + 0.5f) / scale, y = ((float)py + 0.5f) / scale, side = fabsf(x - across / 2) / (across / 2);
    Color p = {0, 0, 0, 0};
    float d = below(dome, side, y), in = below(ring_in, side, y), out = below(ring_out, side, y), far = 1 - smooth(0.55f, 1, side);
    // A shade behind it all, so it stands out from the stars.
    over(&p, (Color){0, 4, 20, 1}, 0.55f * (1 - smooth(-10, 34, out)));
    over(&p, (Color){0x1c, 0x6c, 0xe0, 1}, COVER(in) * (1 - COVER(out)) * (0.35f + 0.6f * far));
    over(&p, RIM, 0.7f * STROKE(out, 1.6f) * (0.25f + 0.75f * far));
    over(&p, (Color){0x18, 0x90, 0xff, 1}, d > 0 ? 0.55f * expf(-d / 4.5f) : 0);
    Color fill = AMONG(inside, -d);
    // A second pane of glass, and a rule of fine marks along the edge.
    over(&fill, (Color){0x3c, 0xa8, 0xff, 1}, 0.16f * (1 - COVER(below(sheen, side, y))) * smooth(-60, 90, y));
    float marks = fabsf(fmodf(x - across / 2 + 14000, 14) - 7), tall = fmodf(fabsf(x - across / 2) + 7, 70) < 14 ? 13 : 8;
    over(&fill, (Color){0x9c, 0xdc, 0xff, 1}, 0.4f * STROKE(marks, 1.6f) * COVER(-d - 6) * COVER(d + 6 + tall));
    over(&p, fill, 1 - COVER(d));
    over(&p, RIM, d < 0 ? 0.45f * expf(d / 4) : 0);
    over(&p, WHITE, STROKE(d, 3.4f) * (0.55f + 0.45f * far) * (1 - 0.35f * smooth(0.2f, 0.6f, side)));
    over(&p, RIM, STROKE(d, 3.4f) * 0.55f * smooth(0.1f, 0.5f, side));
    put(c, px, py, p), put(c, c->width - 1 - px, py, p);
  }
}

enum { FOOTER_TOP = 764, BAR_TOP = 890, BAR_BOTTOM = 958 };
static void paint_footer(UiCanvas *c, int first, int step) {
  static const Stop glass[] = {{780, {0x02, 0x10, 0x3a, 0.72f}}, {888, {0x04, 0x20, 0x60, 0.86f}}, {960, {0x02, 0x12, 0x40, 0.94f}}, {1024, {0, 0x04, 0x18, 0.97f}}};
  static const Stop bar[] = {{BAR_TOP, {0x1c, 0x74, 0xe8, 0.85f}}, {BAR_TOP + 14, {0x0c, 0x48, 0xb0, 0.75f}}, {BAR_BOTTOM, {0x06, 0x24, 0x70, 0.55f}}};
  for (int py = first; py < c->height; py += step) for (int px = 0; px < (c->width + 1) / 2; px++) {
    float x = ((float)px + 0.5f) / scale, y = ((float)py + 0.5f) / scale + FOOTER_TOP, side = fabsf(x - across / 2) / (across / 2), far = 1 - smooth(0.55f, 1, side);
    Color p = {0, 0, 0, 0};
    float out = below(arch_out, side, y), in = below(arch_in, side, y);
    over(&p, (Color){0x18, 0x90, 0xff, 1}, out < 0 ? 0.5f * expf(out / 4.5f) * (0.4f + 0.6f * far) : 0);
    Color band = {0x0c, 0x50, 0xbc, 0.93f};
    over(&band, (Color){0x2c, 0x98, 0xff, 1}, 0.75f * expf(-fmaxf(out, 0) / 9));
    over(&band, (Color){0x04, 0x24, 0x68, 1}, 0.7f * smooth(0.45f, 1, side));
    over(&p, band, COVER(out) * (1 - COVER(in)));
    Color fill = AMONG(glass, y);
    float marks = fabsf(fmodf(x - across / 2 + 14000, 14) - 7), tall = fmodf(fabsf(x - across / 2) + 7, 70) < 14 ? 13 : 8;
    over(&fill, (Color){0x9c, 0xdc, 0xff, 1}, 0.32f * STROKE(marks, 1.6f) * COVER(in - 5) * COVER(5 + tall - in));
    // The bar the buttons are on, with its ends cut slanted.
    float half = across / 2 * 0.86f, end = half - fabsf(x - across / 2) - (y - BAR_TOP) * 0.6f, inside = COVER(end) * COVER(y - BAR_TOP) * COVER(BAR_BOTTOM - y);
    over(&fill, AMONG(bar, y), inside);
    over(&fill, RIM, 0.95f * STROKE(y - BAR_TOP, 2.4f) * COVER(end) + 0.6f * STROKE(y - BAR_BOTTOM, 2) * COVER(end) + 0.8f * STROKE(end, 2.6f) * COVER(y - BAR_TOP) * COVER(BAR_BOTTOM - y));
    over(&p, fill, COVER(in));
    over(&p, WHITE, STROKE(out, 3) * (0.35f + 0.5f * far));
    over(&p, RIM, STROKE(in, 2) * (0.3f + 0.6f * far));
    put(c, px, py, p), put(c, c->width - 1 - px, py, p);
  }
}

// They are as wide as the picture, so several threads draw them, some lines each, and a frame isn't missed.
enum { PAINTERS = 6 };
typedef struct { UiCanvas *canvas; int footer, first; } Painter;
static void *paint_lines(void *of) {
  Painter *p = of;
  (p->footer ? paint_footer : paint_header)(p->canvas, p->first, PAINTERS);
  return 0;
}
static void paint_wide(UiCanvas *c, int footer) {
  pthread_t threads[PAINTERS];
  Painter each[PAINTERS];
  int started[PAINTERS] = {0};
  for (int i = 0; i < PAINTERS; i++) {
    each[i] = (Painter){c, footer, i};
    started[i] = i && !pthread_create(&threads[i], 0, paint_lines, &each[i]);
    if (i && !started[i]) paint_lines(&each[i]);
  }
  paint_lines(&each[0]);
  for (int i = 1; i < PAINTERS; i++) if (started[i]) pthread_join(threads[i], 0);
}

static void paint_glow(UiCanvas *c, float squeeze) {
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    float x = ((float)px + 0.5f) / (float)c->width * 2 - 1, y = ((float)py + 0.5f) / (float)c->height * 2 - 1, r = sqrtf(x * x + y * y);
    float a = clamp01(1 - r) * clamp01(1 - r), core = expf(-r * r * 40);
    if (squeeze > 0) a = clamp01(1 - fabsf(x)) * expf(-y * y * squeeze), a *= clamp01(1 - fabsf(x)), core = a * expf(-y * y * squeeze * 6);
    Color p = {0, 0, 0, 0};
    over(&p, (Color){0x2c, 0x9c, 0xff, 1}, a), over(&p, WHITE, core);
    put(c, px, py, p);
  }
}

// Rings around the globe: a rule of marks and, turning the other way, long arcs.
static void paint_ring(UiCanvas *c, int which) {
  float middle = (float)c->width / 2;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    float x = ((float)px + 0.5f - middle) / scale, y = ((float)py + 0.5f - middle) / scale, r = sqrtf(x * x + y * y), angle = atan2f(y, x) / 6.2831853f + 0.5f;
    Color p = {0, 0, 0, 0};
    float a = 0;
    if (which == RING_TICKS && r > 290 && r < 325) {
      float step = angle * 120, away = fabsf(step - floorf(step) - 0.5f) / 120 * 6.2831853f * r;
      int every = (int)step % 10 == 0;
      a = STROKE(away, every ? 3 : 1.8f) * COVER(r - 304) * COVER((every ? 320 : 312) - r) * (every ? 0.95f : 0.5f);
      a = fmaxf(a, STROKE(r - 299, 1.4f) * 0.45f);
    } else if (which == RING_ARCS && r > 320 && r < 345) {
      float part = angle * 3 - floorf(angle * 3), fade = smooth(0, 0.42f, part) * (part < 0.5f);
      a = STROKE(r - 332, 5) * fade, a = fmaxf(a, 0.35f * STROKE(r - 340, 1.4f) * (part > 0.55f && part < 0.95f));
    } else if (which == MARKER && r > 30 && r < 56) {
      float part = angle * 2 - floorf(angle * 2), fade = smooth(0, 0.3f, part) * (part < 0.6f);
      a = STROKE(r - 42, 5) * fade + 0.4f * fade * expf(-fabsf(r - 42) / 4);
    }
    over(&p, RIM, a);
    put(c, px, py, p);
  }
}

static void paint_plain(UiCanvas *c, int which, float w, float h) {
  UiPoint q[6];
  switch (which) {
  case PLATE:  // Behind a place's name.
    q[0] = (UiPoint){34, 2}, q[1] = (UiPoint){w - 34, 2}, q[2] = (UiPoint){w - 4, h - 2}, q[3] = (UiPoint){4, h - 2};
    ui_fill_shape(c, q, 4, 1, UI_RGBA(0x0a, 0x3c, 0x9c, 0xb0), UI_RGBA(0x04, 0x18, 0x54, 0xe8));
    ui_line(c, 34, 2, w - 34, 2, 1.6f, UI_RGBA(0x5c, 0xac, 0xff, 0xa0));
    ui_line(c, 4, h - 3, w - 4, h - 3, 4, UI_RGBA(0x74, 0xd6, 0xff, 0xff));
    ui_line(c, 34, 2, 4, h - 2, 2, UI_RGBA(0x74, 0xd6, 0xff, 0xc0)), ui_line(c, w - 34, 2, w - 4, h - 2, 2, UI_RGBA(0x74, 0xd6, 0xff, 0xc0));
    break;
  case LABEL:
    ui_fill_box(c, 1, 1, w - 2, h - 2, 11, UI_RGBA(0x10, 0x44, 0xb4, 0xe8), UI_RGBA(0x03, 0x14, 0x50, 0xf4));
    ui_fill_box(c, 5, 5, w - 10, h * 0.36f, 7, UI_RGBA(0x84, 0xc8, 0xff, 0x58), UI_RGBA(0x4c, 0x94, 0xf4, 0x10));
    for (int i = 0; i < 6; i++) ui_line_box(c, 4 + (float)i, 4 + (float)i, w - 8 - 2 * (float)i, h - 8 - 2 * (float)i, 9 - (float)i, 1.4f, UI_RGBA(0x1c, 0x84, 0xff, (uint32_t)(0xa0 * (1 - i / 6.0f) * (1 - i / 6.0f))));
    ui_line_box(c, 1, 1, w - 2, h - 2, 11, 2.8f, UI_RGBA(0x9c, 0xdc, 0xff, 0xff));
    break;
  case LABEL_CHOSEN: case ROW_CHOSEN: {
    float r = which == ROW_CHOSEN ? 12 : 11, part = 0.44f;
    ui_fill_box(c, 1, 1, w - 2, h - 2, r, UI_RGBA(0x5a, 0x86, 0xf4, 0xff), UI_RGBA(0xb4, 0xe6, 0xff, 0xff));
    ui_fill_box(c, 3, 3, w - 6, h * part, r - 2, UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0x6c, 0x98, 0xf8, 0xff));
    ui_line_box(c, 1, 1, w - 2, h - 2, r, 3.4f, UI_RGBA(0xff, 0xff, 0xff, 0xff));
    break;
  }
  case HALO:
    for (int i = 0; i < 18; i++) ui_line_box(c, (float)i, (float)i, w - 2 * (float)i, h - 2 * (float)i, 30 - (float)i, 1.6f, UI_RGBA(0x2c, 0x9c, 0xff, (uint32_t)(0xe0 * (float)i * (float)i / 324)));
    break;
  case TAIL: case TAIL_CHOSEN: {
    uint32_t light = which == TAIL ? UI_RGBA(0x74, 0xc4, 0xff, 0xff) : UI_RGBA(0xff, 0xff, 0xff, 0xff);
    q[0] = (UiPoint){w * 0.42f, 0}, q[1] = (UiPoint){w - 1, 0}, q[2] = (UiPoint){1, h - 1};
    ui_fill_shape(c, q, 3, 0.5f, light, UI_RGBA(0x3c, 0x98, 0xff, 0xff));
    break;
  }
  case PANEL:
    ui_fill_box(c, 1, 1, w - 2, h - 2, 14, UI_RGBA(0x0a, 0x34, 0x90, 0xd8), UI_RGBA(0x03, 0x12, 0x46, 0xee));
    for (int i = 0; i < 10; i++) ui_line_box(c, 8 + (float)i * 2, 8 + (float)i * 2, w - 16 - (float)i * 4, h - 16 - (float)i * 4, 9, 2.2f, UI_RGBA(0x1c, 0x74, 0xf4, (uint32_t)(0xb0 * (1 - i / 10.0f) * (1 - i / 10.0f))));
    ui_line_box(c, 1, 1, w - 2, h - 2, 14, 3, UI_RGBA(0x9c, 0xc8, 0xf4, 0xff));
    ui_line_box(c, 7, 7, w - 14, h - 14, 10, 2.4f, UI_RGBA(0x2c, 0x84, 0xf8, 0xff));
    break;
  case ROW:
    ui_fill_box(c, 1, 1, w - 2, h - 2, 12, UI_RGBA(0x36, 0x58, 0xb0, 0xd8), UI_RGBA(0x18, 0x3c, 0x7c, 0xe0));
    ui_fill_box(c, 4, 4, w - 8, h * 0.36f, 9, UI_RGBA(0x8c, 0xb8, 0xff, 0x58), UI_RGBA(0x5c, 0x94, 0xf0, 0x10));
    ui_line_box(c, 1, 1, w - 2, h - 2, 12, 2.4f, UI_RGBA(0x8c, 0xb8, 0xec, 0xff));
    break;
  case BAND:
    ui_fill_box(c, 0, 0, w, h, 0, UI_RGBA(0x04, 0x16, 0x5c, 0xc8), UI_RGBA(0x04, 0x20, 0x54, 0xd4));
    ui_fill_box(c, 0, 0, w, 46, 0, UI_RGBA(0x1c, 0x7c, 0xf4, 0xa8), UI_RGBA(0x1c, 0x74, 0xf4, 0)), ui_fill_box(c, 0, h - 46, w, 46, 0, UI_RGBA(0x1c, 0x74, 0xf4, 0), UI_RGBA(0x1c, 0x7c, 0xf4, 0xa8));
    for (int i = 0; i < 2; i++) ui_fill_box(c, 0, i ? h - 4 : 0, w, 4, 0, UI_RGBA(0xa4, 0xdc, 0xff, 0xff), UI_RGBA(0xa4, 0xdc, 0xff, 0xff)), ui_fill_box(c, 0, i ? h - 13 : 11, w, 2, 0, UI_RGBA(0x2c, 0x8c, 0xf8, 0xc0), UI_RGBA(0x2c, 0x8c, 0xf8, 0xc0));
    break;
  case PILL:  // Behind a counter, coming in from the picture's side.
    q[0] = (UiPoint){-20, 2}, q[1] = (UiPoint){w - 28, 2}, q[2] = (UiPoint){w - 3, h - 3}, q[3] = (UiPoint){-20, h - 3};
    ui_fill_shape(c, q, 4, 1.5f, UI_RGBA(0x1c, 0x58, 0xc8, 0xe8), UI_RGBA(0x04, 0x1a, 0x60, 0xf0));
    q[1] = (UiPoint){w - 32, 4}, q[2] = (UiPoint){w - 20, h * 0.42f}, q[3] = (UiPoint){-20, h * 0.42f};
    ui_fill_shape(c, q, 4, 0.5f, UI_RGBA(0x8c, 0xc4, 0xff, 0x80), UI_RGBA(0x3c, 0x84, 0xf0, 0x20));
    ui_line(c, -20, 2.5f, w - 28, 2.5f, 2, UI_RGBA(0x74, 0xc4, 0xff, 0xe0)), ui_line(c, w - 28, 2.5f, w - 4, h - 4, 4, UI_RGBA(0xd8, 0xf2, 0xff, 0xff)), ui_line(c, -20, h - 4, w - 4, h - 4, 4, UI_RGBA(0x5c, 0xbc, 0xff, 0xff));
    ui_fill_box(c, w * 0.465f - h * 0.44f, h * 0.06f, h * 0.88f, h * 0.88f, h * 0.44f, UI_RGBA(0x02, 0x10, 0x48, 0xc0), UI_RGBA(0x04, 0x24, 0x78, 0xc0));
    break;
  case TRACK:
    ui_fill_box(c, 1, 1, w - 2, h - 2, w / 2, UI_RGBA(0x04, 0x18, 0x5c, 0xe0), UI_RGBA(0x04, 0x18, 0x5c, 0xe0));
    ui_line_box(c, 1, 1, w - 2, h - 2, w / 2, 2, UI_RGBA(0x4c, 0x9c, 0xf4, 0xff));
    break;
  case LOCK: {  // Over a place that can't be gone to yet: its card in the dark, with a padlock.
    const float x = w / 2, dark = 3.2f;
    const uint32_t line = UI_RGBA(0x04, 0x10, 0x3c, 0xff), high = UI_RGBA(0xff, 0xf2, 0xa8, 0xff), low = UI_RGBA(0xf0, 0x9c, 0x14, 0xff), steel = UI_RGBA(0xe4, 0xee, 0xf8, 0xff);
    ui_fill_box(c, 1, 1, w - 2, h - 2, 10, UI_RGBA(0x02, 0x08, 0x24, 0xa4), UI_RGBA(0x02, 0x08, 0x24, 0xb8));
    ui_line_box(c, x - 14 - dark, 5 - dark, 28 + 2 * dark, 40 + dark, 14 + dark, 6 + 2 * dark, line), ui_line_box(c, x - 14, 5, 28, 40, 14, 6, steel);
    ui_fill_box(c, x - 21 - dark, 28 - dark, 42 + 2 * dark, 33 + 2 * dark, 7 + dark, line, line), ui_fill_box(c, x - 21, 28, 42, 33, 7, high, low);
    ui_fill_box(c, x - 18, 30, 36, 10, 5, UI_RGBA(0xff, 0xff, 0xff, 0xb0), UI_RGBA(0xff, 0xff, 0xff, 0x10));
    ui_fill_box(c, x - 4.5f, 37, 9, 9, 4.5f, line, line), ui_fill_box(c, x - 2.2f, 43, 4.4f, 11, 2, line, line);
    break;
  }
  case THUMB: ui_fill_box(c, 0, 0, w, h, w / 2, UI_RGBA(0xf0, 0xfa, 0xff, 0xff), UI_RGBA(0x5c, 0xbc, 0xff, 0xff)); break;
  case CHEVRON: case SMALL_CHEVRON: {  // Pointing right.
    float thick = which == CHEVRON ? 0.46f : 0.42f;
    q[0] = (UiPoint){2, 2}, q[1] = (UiPoint){w * thick, 2}, q[2] = (UiPoint){w - 2, h / 2}, q[3] = (UiPoint){w * thick, h - 2}, q[4] = (UiPoint){2, h - 2}, q[5] = (UiPoint){w * (1 - thick), h / 2};
    ui_fill_shape(c, q, 6, 1, UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0x5c, 0xb8, 0xff, 0xff));
    break;
  }
  }
}

static const struct { float w, h; } sizes[SPRITES] = {
  [HEADER] = {0, 210}, [FOOTER] = {0, 1024 - FOOTER_TOP}, [HEADER_NIGHT] = {0, 210}, [FOOTER_NIGHT] = {0, 1024 - FOOTER_TOP}, [GLOW] = {96, 96}, [STREAK] = {260, 40}, [PLATE] = {720, 74}, [LABEL] = {120, 60}, [LABEL_CHOSEN] = {140, 74}, [HALO] = {120, 120},
  [TAIL] = {50, 92}, [TAIL_CHOSEN] = {60, 110}, [PANEL] = {200, 200}, [ROW] = {120, 72}, [ROW_CHOSEN] = {120, 80}, [BAND] = {16, 540}, [PILL] = {352, 68}, [TRACK] = {16, 80}, [THUMB] = {10, 40},
  [CHEVRON] = {54, 96}, [SMALL_CHEVRON] = {30, 48}, [RING_TICKS] = {700, 700}, [RING_ARCS] = {700, 700}, [MARKER] = {120, 120}, [LOCK] = {272, 68},
  [PLACE] = {272, 68}, [PLACE + 1] = {272, 68}, [PLACE + 2] = {272, 68}, [PLACE + 3] = {288, 76}, [PLACE + 4] = {288, 76}, [PLACE + 5] = {288, 76}};

// A place to go to in a country: a card with its sign and name, light when it is the chosen one.
static const char *const place_words[PLACES][WORDS_LANGUAGES] = {
  [TOWN] = {"ビレッジ", "Village", "Village", "Dorf", "Villaggio", "Pueblo"},
  [STAGES] = {"ステージ", "Stage", "Étape", "Level", "Livello", "Fase"},
  [GATE] = {"ガイアゲート", "Gaia Gate", "Porte Gaia", "Gaia-Tor", "Entrata di Gaia", "Entrada Gaia"}};
static void paint_place(UiCanvas *c, int place, int chosen, int language, float w, float h) {
  UiPoint q[8];
  const float r = 10, m = h / 2;
  if (chosen) {
    ui_fill_box(c, 1, 1, w - 2, h - 2, r, UI_RGBA(0x5a, 0x86, 0xf4, 0xff), UI_RGBA(0xb4, 0xe6, 0xff, 0xff));
    ui_fill_box(c, 3, 3, w - 6, h * 0.44f, r - 2, UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0x6c, 0x98, 0xf8, 0xff));
    ui_line_box(c, 1, 1, w - 2, h - 2, r, 3.4f, UI_RGBA(0xff, 0xff, 0xff, 0xff));
  } else {
    ui_fill_box(c, 1, 1, w - 2, h - 2, r, UI_RGBA(0x36, 0x58, 0xb0, 0xf0), UI_RGBA(0x18, 0x3c, 0x7c, 0xf0));
    ui_fill_box(c, 4, 4, w - 8, h * 0.36f, r - 3, UI_RGBA(0x8c, 0xb8, 0xff, 0x58), UI_RGBA(0x5c, 0x94, 0xf0, 0x10));
    ui_line_box(c, 1, 1, w - 2, h - 2, r, 2.4f, UI_RGBA(0x8c, 0xb8, 0xec, 0xff));
  }
  // The sign, on a plate of its own.
  const float box = h - 18, x = 9 + box / 2, k = box / 50;
  ui_fill_box(c, 9, 9, box, box, 7, UI_RGBA(0x0c, 0x54, 0xd0, 0xff), UI_RGBA(0x04, 0x20, 0x6c, 0xff));
  ui_line_box(c, 9, 9, box, box, 7, 2, chosen ? UI_RGBA(0x14, 0x48, 0xc0, 0xff) : UI_RGBA(0x74, 0xc4, 0xff, 0xff));
  const uint32_t light = UI_RGBA(0xff, 0xff, 0xff, 0xff), pale = UI_RGBA(0x8c, 0xd4, 0xff, 0xff), dark = UI_RGBA(0x06, 0x2c, 0x84, 0xff);
#define AT(px, py) (UiPoint){x + (px) * k, m + (py) * k}
  if (place == TOWN) {  // Two houses.
    q[0] = AT(2, -4), q[1] = AT(10, -12), q[2] = AT(18, -4), q[3] = AT(18, 15), q[4] = AT(2, 15);
    ui_fill_shape(c, q, 5, 0.5f, pale, pale);
    q[0] = AT(-19, 0), q[1] = AT(-7, -13), q[2] = AT(5, 0);
    ui_fill_shape(c, q, 3, 1, light, light);
    ui_fill_box(c, x - 16 * k, m - 1 * k, 18 * k, 16.5f * k, 1, light, light);
    ui_fill_box(c, x - 10 * k, m + 5 * k, 6 * k, 10.5f * k, 1, dark, dark), ui_fill_box(c, x + 8 * k, m + 1 * k, 5 * k, 5 * k, 1, dark, dark);
  } else if (place == STAGES) {  // To run ahead.
    for (int i = 0; i < 2; i++) {
      float s = (float)i * 15 - 15;
      q[0] = AT(s, -14), q[1] = AT(s + 7, -14), q[2] = AT(s + 17, 0), q[3] = AT(s + 7, 14), q[4] = AT(s, 14), q[5] = AT(s + 10, 0);
      ui_fill_shape(c, q, 6, 0.5f, i ? light : pale, i ? light : pale);
    }
  } else {  // A temple.
    q[0] = AT(-19, -6), q[1] = AT(0, -16), q[2] = AT(19, -6);
    ui_fill_shape(c, q, 3, 0.8f, light, light);
    for (int i = 0; i < 4; i++) ui_fill_box(c, x + (-16 + (float)i * 9) * k, m - 3 * k, 5 * k, 13 * k, 0.5f, i % 3 ? pale : light, i % 3 ? pale : light);
    ui_fill_box(c, x - 19 * k, m + 11.5f * k, 38 * k, 4.5f * k, 1, light, light);
  }
#undef AT
  const char *text = place_words[place][language];
  UiTextStyle style = {.size = chosen ? 33 : 30, .bold = 1, .color = chosen ? UI_RGBA(0x0c, 0x28, 0x90, 0xff) : light, .outline = chosen ? 0 : UI_RGBA(0x04, 0x14, 0x48, 0xc0), .outline_width = 2, .japanese = language == WORDS_JAPANESE};
  const float from = 9 + box + 12, most = w - from - 12;
  float wide = ui_text_width(text, &style);
  if (wide > most) style.condensed = 1, wide = ui_text_width(text, &style);
  if (wide > most) style.size *= most / wide;
  ui_text(c, from, m, text, &style);
}

// The screens' titles, in letters of the port's own like the options'. The game's are cut from sheets
// with a title every 23 lines, in these orders.
enum { FILE_SELECT, WORLD_MAP, INFORMATION, CAUTION, EXTRAS, STATE, SHAMAR, SPAGONIA, MAZURI, HOLOSKA, CHUN_NAN, APOTOS, ADABAT, TITLES };
static const uint8_t day_titles[] = {FILE_SELECT, WORLD_MAP, SHAMAR, SPAGONIA, MAZURI, HOLOSKA, CHUN_NAN, APOTOS, INFORMATION, CAUTION, ADABAT};
static const uint8_t night_titles[] = {INFORMATION, CAUTION, SHAMAR, SPAGONIA, MAZURI, HOLOSKA, CHUN_NAN, APOTOS, ADABAT};
static const char *const title_words[TITLES][WORDS_LANGUAGES] = {
  [FILE_SELECT] = {"FILE SELECT", "SELECT FILE", "SÉLECTIONNER UN FICHIER", "DATEI WÄHLEN", "SELEZIONA FILE", "SELECCIONAR ARCHIVO"},
  [WORLD_MAP] = {"WORLD MAP", "WORLD MAP", "CARTE DU MONDE", "WELTKARTE", "MAPPA DEL MONDO", "MAPA DEL MUNDO"},
  [INFORMATION] = {"INFORMATION", "INFORMATION", "INFORMATIONS", "INFORMATION", "INFORMAZIONE", "INFORMACIÓN"},
  [CAUTION] = {"CAUTION", "CAUTION", "AVERTISSEMENT", "VORSICHT", "ATTENZIONE", "CUIDADO"},
  [EXTRAS] = {"EXTRA", "EXTRAS", "EXTRAS", "EXTRAS", "EXTRA", "EXTRAS"},
  [STATE] = {"MEDAL LIST", "OVERALL STATUS", "STATUT GÉNÉRAL", "GESAMTSTATUS", "STATO GENERALE", "ESTADO GENERAL"},
  [SHAMAR] = {"SHAMAR"}, [SPAGONIA] = {"SPAGONIA"}, [MAZURI] = {"MAZURI"}, [HOLOSKA] = {"HOLOSKA"}, [CHUN_NAN] = {"CHUN-NAN"}, [APOTOS] = {"APOTOS"}, [ADABAT] = {"ADABAT"}};
enum { TITLE_WIDE = 1240, TITLE_HIGH = 120, TITLE_MIDDLE = 64 };  // The middle of the letters, down the sprite.
static void paint_title(UiCanvas *c, int title, int language) {
  static const Stop face[] = {{0, {255, 255, 255, 1}}, {15, {0xd8, 0xf0, 0xff, 1}}, {20.5f, {0x9c, 0xd4, 0xff, 1}}, {21.5f, {0x4c, 0x9c, 0xf4, 1}}, {42, {0xa4, 0xe0, 0xff, 1}}};
  const Color edge = {0x02, 0x10, 0x48, 1}, glow = {0x3c, 0xb4, 0xff, 1};
  const char *text = title_words[title][language];
  MenuWord word;
  if (!title_letters_spell(text ? text : title_words[title][0], &word)) return;
  float size = fminf(1.2f, 860 / word.wide), fine = c->scale * size;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / c->scale - TITLE_WIDE / 2) / size + word.wide / 2, y = (((float)py + 0.5f) / c->scale - TITLE_MIDDLE) / size + TITLE_LETTERS_HIGH / 2.0f;
    const float away = title_letters_away(&word, x, y), out = fmaxf(away - 6, 0);
    Color p = {0, 0, 0, 0};
    over(&p, glow, 0.8f * expf(-out / 2.4f) + 0.35f * clamp01(1 - out / 26) * expf(-out / 9));
    over(&p, edge, clamp01(0.5f + (6 - away) * fine));
    Color shine = AMONG(face, y);
    over(&shine, WHITE, 0.5f * clamp01(1 + away / 2));
    over(&p, shine, clamp01(0.5f - away * fine));
    put(c, px, py, p);
  }
}

// A country's name, in the gold of the game's own.
enum { NAME_WIDE = 330, NAME_HIGH = 64, FLAG_SIDE = 96, FLAG_BALL = 31, ICON_SIDE = 72 };
static void paint_name(UiCanvas *c, int country, int language) {
  static const char *const names[ART_COUNTRIES] = {"APOTOS", "MAZURI", "HOLOSKA", "SPAGONIA", "CHUN-NAN", "SHAMAR", "ADABAT", "EGGMANLAND"};
  static const char *const japanese[ART_COUNTRIES] = {"アポトス", "マズーリ", "ホロスカ", "スパゴニア", "チュンナン", "シャマール", "アダバタ", "エッグマンランド"};
  static const Stop face[] = {{0, {0xff, 0xfc, 0xb4, 1}}, {17, {0xff, 0xe8, 0x24, 1}}, {23, {0xff, 0xc0, 0x0c, 1}}, {42, {0xf0, 0x84, 0x04, 1}}};
  const Color edge = {0x04, 0x14, 0x84, 1}, below = {0x3c, 0x8c, 0xf4, 1};
  MenuWord word;
  if (language == WORDS_JAPANESE) {
    UiTextStyle style = {.size = 36, .bold = 1, .japanese = 1, .color = UI_RGBA(0xff, 0xd8, 0x24, 0xff), .outline = UI_RGBA(0x04, 0x14, 0x84, 0xff), .outline_width = 4, .align = UI_ALIGN_CENTER};
    const float wide = ui_text_width(japanese[country], &style);
    if (wide > NAME_WIDE - 70) style.size *= (NAME_WIDE - 70) / wide;
    ui_text(c, NAME_WIDE / 2, NAME_HIGH / 2, japanese[country], &style);
    return;
  }
  if (!title_letters_spell(names[country], &word)) return;
  const float size = fminf(0.68f, (NAME_WIDE - 76) / word.wide), fine = c->scale * size;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / c->scale - NAME_WIDE / 2.0f) / size + word.wide / 2, y = (((float)py + 0.5f) / c->scale - NAME_HIGH / 2.0f) / size + TITLE_LETTERS_HIGH / 2.0f;
    const float away = title_letters_away(&word, x, y);
    Color p = {0, 0, 0, 0};
    over(&p, below, clamp01(0.5f + (5 - title_letters_away(&word, x - 2.5f, y - 3.5f)) * fine));
    over(&p, edge, clamp01(0.5f + (5.5f - away) * fine));
    over(&p, AMONG(face, y), clamp01(0.5f - away * fine));
    put(c, px, py, p);
  }
}

// What has words in it, from PLACE to ICONS.
static void paint_words(UiCanvas *c, int which, int language, float w, float h) {
  if (which >= TITLE) paint_title(c, (which - TITLE) % TITLES, language);
  else if (which >= NAME) paint_name(c, which - NAME, language);
  else paint_place(c, (which - PLACE) % PLACES, which - PLACE >= PLACES, language, w, h);
}
static void night_colors(UiCanvas *c) {  // The purples the game has at night.
  for (size_t i = 0; i < (size_t)c->width * c->height; i++) {
    uint8_t *p = c->pixels + i * 4;
    float r = p[0], g = p[1], b = p[2];
    p[0] = (uint8_t)(0.3f * r + 0.5f * g + 0.2f * b), p[1] = (uint8_t)(0.9f * r + 0.1f * g);
  }
}
static int is_night(int which) { return which == HEADER_NIGHT || which == FOOTER_NIGHT || (which >= TITLE + TITLES && which < ICONS); }

// Another language's words are drawn by a thread of their own, and the ones there stay until then:
// all of the map's at once took a tenth of a second, with the game waiting.
enum { IDLE, ASKED, PAINTING, PAINTED };
static struct { int state, language, wide, high; float w, h, scale; UiCanvas canvas; } renewed[ICONS];
static pthread_mutex_t renew_lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t renew_asked = PTHREAD_COND_INITIALIZER;

static void *renew_words(void *nothing) {
  pthread_mutex_lock(&renew_lock);
  for (;;) {
    int which = PLACE;
    while (which < ICONS && renewed[which].state != ASKED) which++;
    if (which == ICONS) { pthread_cond_wait(&renew_asked, &renew_lock); continue; }
    renewed[which].state = PAINTING;
    const int language = renewed[which].language, wide = renewed[which].wide, high = renewed[which].high;
    const float w = renewed[which].w, h = renewed[which].h;
    UiCanvas c = {.scale = renewed[which].scale};
    pthread_mutex_unlock(&renew_lock);
    ui_canvas_size(&c, wide, high);
    if (c.pixels) paint_words(&c, which, language, w, h);
    if (c.pixels && is_night(which)) night_colors(&c);
    pthread_mutex_lock(&renew_lock);
    renewed[which].canvas = c, renewed[which].state = PAINTED;
  }
  return nothing;
}

// Whether the sprite, of the right size but in another language, is to be used as it is now.
static int renew_later(Sprite *s, int which, int language) {
  static int there;
  pthread_t thread;
  if (!there && !(there = !pthread_create(&thread, 0, renew_words, 0))) return 0;
  pthread_mutex_lock(&renew_lock);
  if (renewed[which].state == PAINTED) {
    UiCanvas c = renewed[which].canvas;
    if (c.pixels && renewed[which].language == language && c.width == s->wide && c.height == s->high) {
      gx_backend->texture_upload(s->texture, (uint32_t)c.width, (uint32_t)c.height, 1, c.pixels);
      s->language = language;
    }
    free(c.pixels);
    renewed[which].canvas = (UiCanvas){0}, renewed[which].state = IDLE;
  }
  if (s->language != language && renewed[which].state == IDLE) {
    renewed[which].language = language, renewed[which].wide = s->wide, renewed[which].high = s->high;
    renewed[which].w = s->w, renewed[which].h = s->h, renewed[which].scale = scale, renewed[which].state = ASKED;
    pthread_cond_signal(&renew_asked);
  }
  pthread_mutex_unlock(&renew_lock);
  return 1;
}

static Sprite *sprite(int which) {
  Sprite *s = &sprites[which];
  float w = which >= ICONS ? ICON_SIDE : which >= TITLE ? TITLE_WIDE : which >= NAME ? NAME_WIDE : which >= FLAG && which < PLACE ? FLAG_SIDE : sizes[which].w > 0 ? sizes[which].w : across, h = which >= ICONS ? ICON_SIDE : which >= TITLE ? TITLE_HIGH : which >= NAME ? NAME_HIGH : which >= FLAG && which < PLACE ? FLAG_SIDE : sizes[which].h;
  int wide = (int)ceilf(w * scale), high = (int)ceilf(h * scale);
  int language = which >= PLACE && which < ICONS ? options_menu_language() : 0;
  if (which >= NAME && which < TITLE && language != WORDS_JAPANESE) language = WORDS_ENGLISH;  // The same in all the others.
  if (s->texture && s->wide == wide && s->high == high && (s->language == language || renew_later(s, which, language))) return s;
  s->language = language;
  UiCanvas c = {0};
  ui_canvas_size(&c, wide, high);
  if (!c.pixels) return 0;
  c.scale = scale;
  if (which == HEADER || which == HEADER_NIGHT) paint_wide(&c, 0);
  else if (which == FOOTER || which == FOOTER_NIGHT) paint_wide(&c, 1);
  else if (which == GLOW || which == STREAK) paint_glow(&c, which == STREAK ? 12 : 0);
  else if (which == RING_TICKS || which == RING_ARCS || which == MARKER) paint_ring(&c, which);
  else if (which >= ICONS) badge(&c, which < ICONS + 2 ? which - ICONS : BADGE_SUN + (which - ICONS - 2) / BADGE_TURNS, (which - ICONS - 2) & 7, 0, 0, ICON_SIDE);
  else if (which >= PLACE) paint_words(&c, which, language, w, h);
  else if (which >= FLAG) map_art_sign(&c, which - FLAG, FLAG_SIDE / 2, FLAG_SIDE / 2 - 3, FLAG_BALL);
  else paint_plain(&c, which, w, h);
  if (is_night(which)) night_colors(&c);
  if (!s->texture) s->texture = gx_backend->texture_create();
  gx_backend->texture_upload(s->texture, (uint32_t)wide, (uint32_t)high, 1, c.pixels);
  free(c.pixels);
  s->wide = wide, s->high = high, s->w = w, s->h = h;
  return s;
}

// ---- Laying them down, in the game's units.
enum { LAID = 2, ADDED = 1 };
#define WIDE_UNIT 2.844f  // What unit_x is in 16:9.
static float view[3][4];  // The game's own matrix, from its units to the camera's.
static Vertex laid[9 * 6];
static int corners;

static void corner(float x, float y, float u, float v, float alpha, int how) {
  Vertex *p = &laid[corners++];
  memset(p, 0, sizeof *p);
  for (int i = 0; i < 3; i++) p->position[i] = view[i][0] * x + view[i][1] * y - view[i][2] + view[i][3];
  for (int i = 0; i < 4; i++) p->color[0][i] = how == ADDED && i < 3 ? 1 : alpha;
  p->uv[0][0] = u, p->uv[0][1] = v;
}
static void patch(Box b, Box uv, float alpha, int how) {
  corner(b.left, b.top, uv.left, uv.top, alpha, how), corner(b.left, b.bottom, uv.left, uv.bottom, alpha, how), corner(b.right, b.top, uv.right, uv.top, alpha, how);
  corner(b.right, b.top, uv.right, uv.top, alpha, how), corner(b.left, b.bottom, uv.left, uv.bottom, alpha, how), corner(b.right, b.bottom, uv.right, uv.bottom, alpha, how);
}
static void send(Sprite *s, int how) { gx_draw_lights(s->texture, laid, corners, how), corners = 0; }

static void lay(int which, Box b, float alpha, int how, int turned) {
  Sprite *s = alpha > 0.004f ? sprite(which) : 0;
  if (!s) return;
  patch(b, (Box){turned & 1, turned >> 1 & 1, !(turned & 1), !(turned >> 1 & 1)}, clamp01(alpha), how), send(s, how);
}
// With its corners kept as they are, `edge` wide, and the rest stretched.
static void lay_frame(int which, Box b, float edge, float alpha, int how) {
  Sprite *s = alpha > 0.004f ? sprite(which) : 0;
  if (!s) return;
  float ex = fminf(edge / unit_x, (b.right - b.left) / 2), ey = fminf(edge / unit_y, (b.bottom - b.top) / 2), x[4] = {b.left, b.left + ex, b.right - ex, b.right}, y[4] = {b.top, b.top + ey, b.bottom - ey, b.bottom};
  float u[4] = {0, edge / s->w, 1 - edge / s->w, 1}, v[4] = {0, edge / s->h, 1 - edge / s->h, 1};
  for (int j = 0; j < 3; j++) for (int i = 0; i < 3; i++) patch((Box){x[i], y[j], x[i + 1], y[j + 1]}, (Box){u[i], v[j], u[i + 1], v[j + 1]}, clamp01(alpha), how);
  send(s, how);
}
// Turned about its middle, by an angle.
static void lay_turned(int which, float x, float y, float size, float angle, float alpha, int how) {
  Sprite *s = alpha > 0.004f ? sprite(which) : 0;
  if (!s) return;
  float co = cosf(angle) * size / 2, si = sinf(angle) * size / 2, wide = how == ADDED ? unit_x : WIDE_UNIT;  // The globe and flags are narrower in 4:3.
  static const float at[6][2] = {{-1, -1}, {-1, 1}, {1, -1}, {1, -1}, {-1, 1}, {1, 1}};
  for (int i = 0; i < 6; i++) corner(x + (at[i][0] * co * s->w - at[i][1] * si * s->h) / wide, y + (at[i][0] * si * s->w + at[i][1] * co * s->h) / unit_y, (at[i][0] + 1) / 2, (at[i][1] + 1) / 2, clamp01(alpha), how);
  send(s, how);
}
static Box grown(Box b, float by) { return (Box){b.left - by / unit_x, b.top - by / unit_y, b.right + by / unit_x, b.bottom + by / unit_y}; }

// ---- What is on the screen.
enum { ROWS = 5, NO_GROUP = 0 };
static struct {
  uint64_t started, counter_at[4], list_at, row_at[ROWS], chosen_at, globe_at, globe_seen;
  uint64_t counter_seen[4], list_seen, row_seen[ROWS], panel_seen, place_seen;
  float chosen_y;
} is;
static struct { int header, footer, ring, arrows[2], titles; } done;  // In this frame.
static int night;       // Whether the frame is a town's by night.
static uint64_t now;
static float seconds;   // Since it all began, starting over now and then.
static Box panel_box;
static Box chosen_row;  // Of the list, where it was last drawn.
static float counter_shift;
static float chosen_flag;  // How much of the arcs about it is seen: the chosen country's flag comes right after its label.
static struct { int kind, chosen; Box box, tail; float alpha; int tail_there, framed; } group;

static float beat(float times) { return 0.5f + 0.5f * sinf(fmodf(seconds * times, 6.2831853f)); }
static float since(uint64_t at) { return (float)(now - at) / 1e9f; }
// When something that wasn't there came: a quarter of a second without it, and it comes again.
static float shown_for(uint64_t *at, uint64_t *seen) {
  if (now - *seen > 250000000ull) *at = now;
  *seen = now;
  return since(*at);
}

static Box box_of(const Vertex *v) {
  Box b = {v[0].position[0], v[0].position[1], v[0].position[0], v[0].position[1]};
  for (int i = 1; i < CORNERS; i++) {
    b.left = fminf(b.left, v[i].position[0]), b.right = fmaxf(b.right, v[i].position[0]);
    b.top = fminf(b.top, v[i].position[1]), b.bottom = fmaxf(b.bottom, v[i].position[1]);
  }
  return b;
}
static void join(Box *b, Box with) {
  b->left = fminf(b->left, with.left), b->right = fmaxf(b->right, with.right), b->top = fminf(b->top, with.top), b->bottom = fmaxf(b->bottom, with.bottom);
}

static float bob(float x) { return 1.4f * sinf(fmodf(seconds * 2.1f, 6.2831853f) + x * 0.012f); }
// How far to the side a row of the list still is, as it comes in.
enum { LIST_TOP = 148, ROW_STEP = 46 };
static int row_of(float y) { int row = (int)floorf((y - LIST_TOP) / ROW_STEP); return row < 0 ? 0 : row >= ROWS ? ROWS - 1 : row; }
static float row_come(float y) { return ease(since(is.row_at[row_of(y)]) / 0.4f); }

// A light that runs along one of the frame's curves, from the middle to both sides.
static void run_light(Curve c, float late, float alpha) {
  float at = fmodf(seconds + late, 5.5f) / 2.6f;
  if (at > 1.1f) return;
  for (int half = -1; half <= 1; half += 2) for (int i = 0; i < 7; i++) {
    float side = at - (float)i * 0.016f;
    if (side < 0 || side > 1) continue;
    float x = 320 + (float)half * side * 320, y = curve_y(c, side) / unit_y, size = 1 - (float)i * 0.1f;
    float much = alpha * (1 - (float)i / 7) * (1 - 0.5f * side);
    lay_turned(GLOW, x, y, size, 0, much, ADDED);
  }
}

static void draw_ring(void) {
  if (done.ring || now - is.globe_seen > 250000000ull) return;
  done.ring = 1;
  float in = ease(since(is.globe_at) / 0.9f), size = 1.25f - 0.25f * in;
  lay_turned(RING_TICKS, 320, 240, size, seconds * 0.10471976f, 0.55f * in, LAID);
  lay_turned(RING_ARCS, 320, 240, size, -seconds * 0.31415927f, (0.6f + 0.25f * beat(1.5f)) * in, LAID);
}

// The game slides its own in and out: these are as far from their places as they are.
static void draw_header(float alpha, float off) {
  if (done.header) return;
  done.header = 1;
  lay(night ? HEADER_NIGHT : HEADER, (Box){0, off, 640, off + 210 / unit_y}, alpha, LAID, 0);
  if (fabsf(off) < 1) run_light(dome, 0, alpha);
}
static void draw_footer(float alpha, float off) {
  if (done.footer) return;
  done.footer = 1;
  lay(night ? FOOTER_NIGHT : FOOTER, (Box){0, off + FOOTER_TOP / unit_y, 640, off + 480}, alpha, LAID, 0);
  if (fabsf(off) > 1) return;
  run_light(arch_out, 2.75f, alpha);
  // And one along the bar, slowly.
  float at = fmodf(seconds, 7) / 3.5f;
  if (at < 1) lay_turned(STREAK, 60 + 520 * at, BAR_TOP / unit_y, 1, 0, 0.8f * alpha * sinf(at * 3.1415927f), ADDED);
}

static void finish_group(void) {
  int kind = group.kind;
  if (!kind) return;
  group.kind = NO_GROUP;
  Box b = group.box;
  float a = group.alpha;
  if (b.right - b.left < 3 || b.bottom - b.top < 3) return;
  if (kind == BALLOON) {
    float off = bob((b.left + b.right) / 2);
    b.top += off, b.bottom += off;
    if (group.chosen) {
      lay_frame(HALO, grown(b, 14), 34, a * (0.45f + 0.55f * beat(4)), LAID);
      if (group.tail_there) lay(TAIL_CHOSEN, (Box){group.tail.left, b.bottom - 1.5f, group.tail.right, group.tail.bottom}, a, LAID, 0);
      lay_frame(LABEL_CHOSEN, b, 20, a, LAID);
      float gleam = fmodf(seconds, 2.4f) / 1.1f;
      if (gleam < 1) lay(STREAK, (Box){b.left + (b.right - b.left - 60) * gleam, b.top - 6, b.left + (b.right - b.left - 60) * gleam + 60, b.top + 7}, a * sinf(gleam * 3.14159f), ADDED, 0);
      if (group.tail_there) chosen_flag = a;
    } else {
      if (group.tail_there) lay(TAIL, (Box){group.tail.left, b.bottom - 1.5f, group.tail.right, group.tail.bottom}, a, LAID, 0);
      lay_frame(LABEL, b, 18, a, LAID);
    }
  } else if (kind == PANEL_FILL) {
    lay_frame(HALO, grown(b, 14), 34, a * 0.6f, LAID);
    lay_frame(PANEL, b, 40, a, LAID);
    // As it closes, what it had stays where it was, and is left out all the same.
    if (now - is.panel_seen < 100000000ull && fabsf(b.left - panel_box.left) < 3 && fabsf(b.right - panel_box.right) < 3) panel_box.top = fminf(panel_box.top, b.top), panel_box.bottom = fmaxf(panel_box.bottom, b.bottom);
    else panel_box = b;
    is.panel_seen = now;
  } else if (kind == LIST) {
    float y = (b.top + b.bottom) / 2, in, shift;
    int row = row_of(b.top + 12);
    shown_for(&is.row_at[row], &is.row_seen[row]);
    in = row_come(b.top + 12), shift = (1 - in) * 90;
    b.left += shift, b.right += shift;
    if (group.chosen) {
      if (fabsf(is.chosen_y - y) > 4) is.chosen_at = now, is.chosen_y = y;
      float pop = 1 - ease(since(is.chosen_at) / 0.28f);
      chosen_row = b;
      Box larger = grown(b, 3 + 7 * pop);
      lay_frame(HALO, grown(larger, 14), 34, a * in * (0.5f + 0.5f * beat(4)), LAID);
      lay_frame(ROW_CHOSEN, larger, 22, a * in, LAID);
      if (pop > 0.01f) lay_frame(HALO, grown(larger, 10 + 30 * (1 - pop)), 34, a * pop, ADDED);
      float gleam = fmodf(since(is.chosen_at), 2.6f) / 1.2f;
      if (gleam < 1) lay(STREAK, (Box){b.left + (b.right - b.left - 110) * gleam, b.top - 9, b.left + (b.right - b.left - 110) * gleam + 110, b.top + 7}, a * sinf(gleam * 3.14159f), ADDED, 0);
    } else lay_frame(ROW, b, 20, a * in, LAID);
  } else if (kind == ARROWS) {  // The scroll bar's place in the list, kept apart from the arrows by its shape.
    lay_frame(TRACK, (Box){(b.left + b.right) / 2 - 2.8f, b.top, (b.left + b.right) / 2 + 2.8f, b.bottom}, 8, a, LAID);
  }
}
// Somewhere to go to in a country.
static void draw_place(Box b, int place, int chosen, float alpha) {
  if (!chosen) { lay(PLACE + place, b, alpha, LAID, 0); return; }
  static int last_place;
  static uint64_t since_when;
  if (last_place != place || now - is.place_seen > 250000000ull) last_place = place, since_when = now;
  is.place_seen = now;
  float pop = 1 - ease(since(since_when) / 0.25f);
  b = grown(b, 5 * pop);
  lay_frame(HALO, grown(b, 13), 34, alpha * (0.45f + 0.55f * beat(4)), LAID);
  lay(PLACE + PLACES + place, b, alpha, LAID, 0);
  float gleam = fmodf(since(since_when), 2) / 0.9f;
  if (gleam < 1) for (int i = 0; i < 2; i++) {
    float from = b.left + (b.right - b.left - 50) * (i ? 1 - gleam : gleam), edge = i ? b.bottom : b.top;
    lay(STREAK, (Box){from, edge - 6, from + 50, edge + 6}, alpha * sinf(gleam * 3.14159f), ADDED, 0);
  }
}
static void begin(int kind, Box b, float alpha) {
  finish_group();
  memset(&group, 0, sizeof group);
  group.kind = kind, group.box = b, group.alpha = alpha;
}

// Which sheet a texture is. Its bytes are read whole once, and a few of them each frame after that.
static int kind_of(uint32_t address, uint32_t image, unsigned frame) {
  enum { SLOTS = 256, TASTES = 48 };
  static struct { uint32_t address, image; uint64_t taste; unsigned frame; int kind; } known[SLOTS];
  static const uint8_t bits[16] = {4, 8, 8, 16, 16, 16, 32, 0, 4, 8, 16, 0, 0, 0, 4, 0};
  uint32_t at = (address >> 5) * 2654435761u >> 24, w = (image & 0x3ff) + 1, h = (image >> 10 & 0x3ff) + 1, bytes = w * h * bits[image >> 20 & 15] / 8;
  if (known[at].address == address && known[at].image == image && known[at].frame == frame) return known[at].kind;
  if (bytes < 1024 || bytes > 65536) return OTHER;
  const uint8_t *p = host(address | 0x80000000u);
  if (!p || !host((address + bytes - 1) | 0x80000000u)) return OTHER;
  uint64_t taste = 1469598103934665603ull;
  for (uint32_t i = 0; i < TASTES; i++) taste = (taste ^ *(const uint64_t *)(p + (uint64_t)(bytes - 8) * i / (TASTES - 1) / 8 * 8)) * 1099511628211ull;
  if (known[at].address != address || known[at].image != image || known[at].taste != taste) {
    uint64_t hash = 1469598103934665603ull;
    for (uint32_t i = 0; i < bytes; i++) hash = (hash ^ p[i]) * 1099511628211ull;
    known[at].address = address, known[at].image = image, known[at].taste = taste, known[at].kind = OTHER;
    for (size_t i = 0; i < sizeof sheets / sizeof *sheets; i++) if (sheets[i].hash == hash) known[at].kind = sheets[i].kind;
  }
  known[at].frame = frame;
  return known[at].kind;
}

static void move(Vertex *v, float x, float y) { for (int i = 0; i < CORNERS; i++) v[i].position[0] += x, v[i].position[1] += y; }

// Whether what is laid is the picture itself, as the game does smaller and back for its glare. The sheets' sides are all powers of two.
static int of_picture(void) { const uint32_t last = gx.bp[BP_IMAGE] & 0x3ff; return (last & (last + 1)) != 0; }

// Whether something is in the middle of the screen, where the port draws a page of its own (map_screens.c).
static int under_mine(const Vertex *v) {
  if (of_picture()) return 0;
  memcpy(view, &gx.xf[v[0].matrix[0] * 4], sizeof view);
  const Box b = box_of(v);
  const float x = (b.left + b.right) / 2, y = (b.top + b.bottom) / 2;
  // What is as wide as the screen and as high is the dark of a change of screens.
  return x > -40 && x < 680 && y > 62 && y < 372 && (b.right - b.left < 600 || b.bottom - b.top < 330);
}

int menu_skin(Vertex *v, int count, int strip, unsigned frame) {
  static unsigned last_frame;
  static int over_label;
  static unsigned notice_frame;
  static int over_dark;
  if (frame != notice_frame) notice_frame = frame, over_dark = 0;
  // A stage's pause has no arcs of the game's to tell it by.
  if (gx.xf[FLAT] && count >= CORNERS && (pause_menu_covers() || (map_screens_notice() && sharp_menus_on()))) {
    memcpy(view, &gx.xf[v[0].matrix[0] * 4], sizeof view);
    const Box b = box_of(v);
    // The game's notice, or its pause menu, is all that comes after the dark it lays over the picture.
    // The pause's is a sheet of 8 by 8: others, before what a stage has on its screen, are for its fades.
    const float *color = v[0].color[0];
    if (b.right - b.left > 639 && b.bottom - b.top > 479) { if (color[0] + color[1] + color[2] == 0 && !of_picture() && (!pause_menu_covers() || (gx.bp[BP_IMAGE] & 0x3ff) == 7)) {
      over_dark = 1;
      if (!pause_menu_covers() && color[3] > 0) {  // The map's notice doesn't wait for its dark to come in (map_screens.c), so it's kept from coming at once.
        static uint64_t last;
        static float shown;
        const uint64_t time = host_nanoseconds();
        shown = time - last > 100000000ull ? 0 : fminf(color[3], shown + (float)(time - last) / 300e6f);
        last = time;
        for (int i = 0; i < count; i++) v[i].color[0][3] = shown;
      }
    } }
    else if (pause_menu_covers()) {
      // As it closes its dark goes before the rest does, which is told by the sheets it was drawn with.
      static uint32_t sheets_of[8];
      static int next;
      static uint64_t seen;
      const uint32_t address = gx.bp[BP_ADDRESS] & 0xffffff;
      const uint64_t time = host_nanoseconds();
      int known = 0;
      if (time - seen > 2000000000ull) memset(sheets_of, 0, sizeof sheets_of);
      seen = time;
      for (int i = 0; i < 8; i++) known |= sheets_of[i] == address;
      if (over_dark && !known) sheets_of[next++ % 8] = address;
      if (over_dark || known) return 1;
    } else if (over_dark) return 1;
  }
  if (gx.xf[FLAT] && count >= CORNERS && (map_screens_hides() || map_screens_goes()) && sharp_menus_on() && under_mine(v)) {
    // Once its page is left, only what was drawn with that page's sheets is still kept out: the map is back.
    static uint32_t sheets_of[32];
    static int next;
    const uint32_t address = gx.bp[BP_ADDRESS] & 0xffffff;
    int known = 0;
    for (int i = 0; i < 32; i++) known |= sheets_of[i] == address;
    // The map's own go as the page comes, so they are told apart by a page that has been there for a while.
    static uint64_t hidden_since, hidden_at;
    const uint64_t time = host_nanoseconds();
    if (map_screens_hides()) {
      if (time - hidden_at > 100000000ull) hidden_since = time, memset(sheets_of, 0, sizeof sheets_of), known = 0;
      hidden_at = time;
      if (!known && time - hidden_since > 250000000ull && v[0].color[0][3] > 0.02f) sheets_of[next++ % 32] = address;
    }
    if (map_screens_hides() || known) return 1;
  }
  if (!gx.xf[FLAT] || count != CORNERS || !strip) {
    if (group.kind) finish_group();
    return 0;
  }
  const uint32_t image = gx.bp[BP_IMAGE], address = (gx.bp[BP_ADDRESS] & 0xffffff) << 5;
  // The file select has the system's pointer. The game draws its own there on another path than its other screens, in three
  // pieces: the only ones of that screen on sheets this small.
  const uint32_t side = (image & 0x3ff) + 1;
  if ((side == 32 || side == 16) && (image >> 10 & 0x3ff) + 1 == side && save_select_there()) return 1;
  const int kind = kind_of(address, image, frame);
  if (kind == ARCS_ABOVE || kind == ARCS_BELOW) sharp_menus_saw_arcs();
  if (!sharp_menus_on()) { group.kind = NO_GROUP; return 0; }
  now = host_nanoseconds();
  if (!is.started) is.started = now;
  seconds = (float)((double)((now - is.started) % 3600000000000ull) / 1e9);
  if (frame != last_frame) {
    last_frame = frame, over_label = 0;
    memset(&done, 0, sizeof done), group.kind = NO_GROUP;
    chosen_flag = 0;
    int high = video_settings_menu_lines(), wide = high ? video_settings_area_width() * high / video_settings_area_height() : 0;
    if (high < 200 || wide < 200) high = 1080, wide = 1920;
    scale = (float)high / 1024, across = (float)wide / scale, unit_x = across / 640;
  }
  if (!scale) return 0;
  const float *m = (const float *)&gx.xf[v[0].matrix[0] * 4];
  memcpy(view, m, sizeof view);

  const Box b = box_of(v);
  const float *color = v[0].color[0], alpha = color[3], u = fminf(v[0].uv[0][0], v[2].uv[0][0]), right = fmaxf(v[0].uv[0][0], v[2].uv[0][0]), t = v[0].uv[0][1];
  const float wide = b.right - b.left, high = b.bottom - b.top, x = (b.left + b.right) / 2, y = (b.top + b.bottom) / 2;
  const int adds = (gx.bp[BP_BLEND_MODE] >> 5 & 7) == 1;
  // A town by night has the same frame in purple.
  const int blue = color[1] >= color[0];

  if (kind != OTHER && kind != BALLOON && (kind < ICON_HEADS || kind > ICON_MOON)) over_label = 0;
  switch (kind) {
  case ARCS_ABOVE: case ARCS_ABOVE_PIECES:
    if (pause_menu_covers()) return 1;
    if (wide > 800) break;  // The dark behind a whole screen.
    if (alpha < 0.02f || kind == ARCS_ABOVE_PIECES) return 1;
    night = !blue;
    if (b.left < -50 && b.right < 200) done.header = done.footer = 0;  // The first of them: a loading screen is drawn twice in what counts as a frame.
    finish_group(), draw_ring();
    draw_header(alpha / 0.75f, b.top + 2);
    return 1;
  case ARCS_BELOW: case BOTTOM_BAR:
    if (pause_menu_covers()) return 1;
    if (!done.header) break;
    if (alpha < 0.02f || kind == BOTTOM_BAR) return 1;
    finish_group();
    draw_footer(high < 60 ? alpha / 0.5f : alpha, b.top - (high < 60 ? 372 : 366));
    return 1;

  case BALLOON: {
    if (alpha < 0.02f) return 1;
    draw_ring();
    // Cut from the pointed frame, and the one with its body in one color, or the shine and shades of the chosen one.
    const int frame_piece = u < 0.49f && right < 0.49f, tail = frame_piece && high > wide * 1.6f && t < 0.1f && high > 30 && wide > 8;
    if (!frame_piece && color[0] > 0.9f) return 1;  // Its shine, which mine has.
    if (!frame_piece && group.kind != BALLOON) begin(BALLOON, b, alpha / 0.59f), group.chosen = color[2] > 0.6f || color[2] < 0.35f, over_label = 0;
    else if (group.kind != BALLOON) return 1;
    if (frame_piece) {
      group.alpha = alpha;
      if (tail) {
        // The point is at the bottom, where the sheet has it: to the left.
        group.tail = b, group.tail_there = 1;
        return 1;
      }
    }
    if (!frame_piece && t > 0.7f) return 1;
    if (frame_piece && !group.framed) group.framed = 1, group.box = b;  // The chosen one's shade is larger than it.
    join(&group.box, b);
    return 1;
  }
  case PANEL_FILL: case PANEL_LINE:
    if (alpha < 0.02f) return 1;
    draw_ring();
    if (group.kind != PANEL_FILL) begin(PANEL_FILL, b, alpha / 0.5f);
    join(&group.box, b);
    if (kind == PANEL_LINE) group.alpha = alpha;
    return 1;

  case COUNTER: {
    finish_group();
    int row = (int)((b.top - 80) / 34);
    row = row < 0 ? 0 : row > 3 ? 3 : row;
    if (u > 0.64f) {
      if (now - is.globe_seen > 400000000ull) is.globe_at = now;
      is.globe_seen = now;
      if (b.left < 40 && u < 0.7f && right < 0.7f) {
        counter_shift = -(1 - ease((shown_for(&is.counter_at[row], &is.counter_seen[row]) - 0.08f * (float)row) / 0.4f)) * 130;
        lay(PILL, (Box){counter_shift, b.top, counter_shift + 352 / WIDE_UNIT, b.top + 68 / unit_y}, alpha / 0.59f, LAID, 0);
        float gleam = fmodf(seconds + 6 - 0.25f * (float)row, 6) / 0.9f;
        if (gleam < 1) lay(STREAK, (Box){counter_shift + 90 * gleam - 30, b.bottom - 7, counter_shift + 90 * gleam + 30, b.bottom + 5}, sinf(gleam * 3.14159f), ADDED, 0);
      }
      return 1;
    }
    move(v, counter_shift, 0);
    return 0;
  }
  case ICON_HEADS: case ICON_SUN: case ICON_MOON: {
    finish_group(), move(v, counter_shift, 0);
    const float top = fminf(v[0].uv[0][1], fminf(v[1].uv[0][1], v[2].uv[0][1]));
    const int across_ = kind == ICON_HEADS ? 2 : 4, cell = (int)(u * (float)across_ + 0.4f), line = (int)(top * 2 + 0.4f);
    if (kind == ICON_HEADS && line) return 0;  // The tokens of the day and the night, which aren't drawn anew.
    lay(ICONS + (kind == ICON_HEADS ? cell & 1 : 2 + (kind - ICON_SUN) * BADGE_TURNS + (cell + 4 * line) % BADGE_TURNS), (Box){b.left + counter_shift, b.top, b.right + counter_shift, b.bottom}, alpha, LAID, 0);
    return 1;
  }

  case NAMES: {  // One under another, in the game's own order.
    static const uint8_t order[ART_COUNTRIES] = {ART_APOTOS, ART_SPAGONIA, ART_CHUN_NAN, ART_MAZURI, ART_HOLOSKA, ART_SHAMAR, ART_ADABAT, ART_EGGMANLAND};
    finish_group();
    if (alpha < 0.02f || wide < 4 || high < 4) return 1;
    const float top = fminf(v[0].uv[0][1], v[2].uv[0][1]), off = bob(x), half = wide * 0.5f * NAME_WIDE / 270, tall = high * 0.5f * NAME_HIGH / 45;
    const int row = (int)(top / 0.1215f + 0.5f);
    lay(NAME + order[row < 0 ? 0 : row > 7 ? 7 : row], (Box){x - half, y - tall + off, x + half, y + tall + off}, alpha, LAID, 0);
    return 1;
  }
  case FLAG_SHINE: return 1;  // Mine have theirs.
  case FLAGS: case FLAGS + 1: case FLAGS + 2: case FLAGS + 3: case FLAGS + 4: case FLAGS + 5: case FLAGS + 6: case FLAGS + 7: {
    finish_group();
    if (alpha < 0.02f || wide < 1) return 1;
    // Its ball is in the middle of the sheet, a little up, with a shade below.
    const float middle = b.top + high * 0.425f, half = wide * 0.5f * FLAG_SIDE / 60, tall = high * 0.5f * FLAG_SIDE / 60;
    lay(FLAG + kind - FLAGS, (Box){x - half, middle - tall * 0.94f, x + half, middle + tall * 1.06f}, alpha, LAID, 0);
    if (chosen_flag > 0) lay_turned(MARKER, x, middle, high * unit_y * FLAG_BALL / 60 / 42 * 1.3f * (1 + 0.05f * beat(4)), seconds * 2.0943951f, chosen_flag, LAID), chosen_flag = 0;
    return 1;
  }

  case ARROWS: {
    finish_group();
    int left = x < 320;
    if (done.arrows[left] || adds) return 1;
    done.arrows[left] = 1;
    for (int i = 0; i < 3; i++) {
      float at = fmodf(seconds * 1.1f + (float)i / 3, 1), far = (at - 0.35f) * 26, half = 27 / unit_x * (0.8f + 0.2f * at), tall = 48 / unit_y * (0.8f + 0.2f * at), middle = left ? x - far : x + far;
      lay(CHEVRON, (Box){middle - half, y - tall, middle + half, y + tall}, alpha * sinf(at * 3.14159f), LAID, left);
    }
    return 1;
  }

  case LIST: {
    if (alpha < 0.02f) return 1;
    if (now - is.list_seen > 250000000ull) is.list_at = now;
    is.list_seen = now;
    if (u < 0.28f && t > 0.14f && b.left < 540) {  // A row, in three pieces, or nine as it opens.
      int chosen = t > 0.38f;
      if (group.kind != LIST || group.chosen != chosen || (u < 0.05f && (b.bottom < group.box.top - 1 || b.top > group.box.bottom + 1))) begin(LIST, b, alpha), group.chosen = chosen;
      join(&group.box, b);
      return 1;
    }
    if (u > 0.28f && u < 0.41f && t > 0.75f && t < 0.8f) return 1;  // The chosen row's shade.
    if (u > 0.28f && t > 0.75f && right < 0.49f) return 1;
    if (wide > 500 && t < 0.2f) {
      if (high < 30) return 1;  // Its lines.
      draw_ring(), begin(NO_GROUP, b, 0);
      lay(BAND, (Box){0, b.top - 6, 640, b.bottom}, alpha / 0.55f, LAID, 0);
      float at = fmodf(seconds, 6) / 2.4f;
      if (at < 1) for (int i = 0; i < 2; i++) { float from = i ? 640 - 700 * at : 700 * at - 60; lay_turned(STREAK, from, i ? b.bottom : b.top - 6, 1.3f, 0, alpha * 1.4f, ADDED); }
      return 1;
    }
    if (u > 0.36f && right < 0.49f && t < 0.38f) {
      if (group.kind != ARROWS) begin(ARROWS, b, alpha);
      join(&group.box, b);
      return 1;
    }
    if (u > 0.47f && wide < 6 && high > 4) {
      finish_group();
      lay_frame(THUMB, (Box){x - 1.9f, b.top, x + 1.9f, b.bottom}, 5, alpha, LAID);
      return 1;
    }
    if (t < 0.13f && x > 290 && x < 350) {  // There is more above, or below.
      finish_group();
      if (adds) return 1;
      int down = y > 240;
      if (b.left < 319) for (int i = 0; i < 2; i++) {
        float at = fmodf(seconds * 1.2f + (float)i / 2, 1), off = (at - 0.5f) * 9 * (down ? 1 : -1);
        lay_turned(SMALL_CHEVRON, 320, (down ? 356 : y) + off, 0.8f, down ? 1.5707963f : -1.5707963f, alpha / 0.71f * sinf(at * 3.14159f), LAID);
      }
      return 1;
    }
    break;
  }
  case TITLES_DAY: case TITLES_NIGHT: case TITLE_EXTRAS: case TITLE_STATE: {
    const int row = (int)(fminf(t, fminf(v[1].uv[0][1], v[2].uv[0][1])) * 256 / 23 + 0.4f), rows = kind == TITLES_DAY ? sizeof day_titles : sizeof night_titles;
    if (!done.header || y > 80 || row < 0 || (kind <= TITLES_NIGHT && row >= rows)) break;
    const int title = kind == TITLE_EXTRAS ? EXTRAS : kind == TITLE_STATE ? STATE : (kind == TITLES_DAY ? day_titles : night_titles)[row];
    finish_group();
    if (alpha < 0.02f || done.titles >> title & 1) return 1;
    done.titles |= 1 << title;
    const float half = TITLE_WIDE / 2 / unit_x, top = y - 51 + (78 - TITLE_MIDDLE) / unit_y;
    lay(TITLE + title + (night ? TITLES : 0), (Box){x - half, top, x + half, top + TITLE_HIGH / unit_y}, alpha, LAID, 0);
    return 1;
  }
  default: break;
  }

  // The names of places and screens have words, so their sheets aren't the same in every language: they are told by where they are.
  if (now - is.list_seen < 100000000ull && wide > 100 && wide < 260 && high > 12 && high < 48 && y > 70 && y < 104 && fabsf(x - 320) < 12) {
    finish_group();
    const float half = 126, top = 76, bottom = 110.5f;
    lay(PLATE, (Box){320 - half, top, 320 + half, bottom}, alpha, LAID, 0);
    float gleam = fmodf(seconds, 3.2f) / 1.4f;
    if (gleam < 1) lay(STREAK, (Box){320 - half + (2 * half - 70) * gleam, bottom - 7, 320 - half + (2 * half - 70) * gleam + 70, bottom + 6}, alpha * sinf(gleam * 3.14159f), ADDED, 0);
    move(v, 0, 93.5f - y);
    return 0;
  }
  if (now - is.list_seen < 100000000ull && wide > 150 && high < 5 && y > 104 && y < 114) return 1;  // The line under it, which the plate has.
  // The places to go to, inside the panel. Theirs are small photographs with the word in them, on two sheets, 32
  // lines each: a town, its stages and its temple's gate over and over. The chosen one is larger.
  if (now - is.panel_seen < 100000000ull && b.left > panel_box.left - 4 && b.right < panel_box.right + 4 && b.top > panel_box.top - 4 && b.bottom < panel_box.bottom + 4) {
    const uint32_t sheet_wide = (image & 0x3ff) + 1, sheet_high = (image >> 10 & 0x3ff) + 1;
    if (sheet_wide == 128 && sheet_high == 32) {  // On it, the padlock in the middle of a place that is still closed. The rest is lines.
      if (adds || alpha < 0.02f || right > 0.3f || fabsf(high / fmaxf(wide, 1) - 1.6f) > 0.35f || high < 20) return 1;
      const float half = high * 1.5f, tall = high * 0.5f;
      finish_group();
      lay(LOCK, (Box){x - half, y - tall, x + half, y + tall}, alpha, LAID, 0);
      return 1;
    }
    if (sheet_wide == 256 && (sheet_high == 256 || sheet_high == 128)) {
      if (adds || wide < 88 || wide > 112 || high < 26 || high > 42) return 1;
      const float top = fminf(v[0].uv[0][1], fminf(v[1].uv[0][1], v[2].uv[0][1]));
      const int rows = (int)sheet_high / 32, place = (sheet_high == 128 ? 16 : 0) + ((u + right) / 2 > 0.5f ? rows : 0) + (int)(top * (float)rows + 0.3f);
      // As the panel closes, each goes back to the first of the first sheet: it is still the one it was.
      static int were[8];
      static uint64_t drawn_at;
      if (now - drawn_at > 100000000ull) memset(were, 0, sizeof were);
      drawn_at = now;
      int *was = &were[(int)fmaxf(0, fminf(7, (y - panel_box.top) / 20))];
      if (place) *was = place;
      finish_group();
      draw_place(b, *was % PLACES, wide > 99, alpha);
      return 1;
    }
  }
  // Back from the stages the places are there before their panel has opened, and wait for it.
  if (map_screens_returns() && wide >= 88 && wide <= 112 && high >= 20 && high <= 42 && (image >> 20 & 15) == PHOTOGRAPHS && (image & 0x3ff) == 255 && ((image >> 10 & 0x3ff) == 255 || (image >> 10 & 0x3ff) == 127)) return 1;
  const int had = group.kind;
  finish_group();
  if (had == BALLOON) over_label = 1;
  if (over_label && wide > 30 && high < 45 && high > 10) {  // The name on a label goes with it.
    move(v, 0, bob(x));
    over_label = 2;
    return 0;
  }
  // What is on the list comes in with its row, and the chosen one's words are dark on its light.
  if (now - is.list_seen < 100000000ull && b.left >= 100 && b.right <= 534 && y > LIST_TOP && y < 345 && high < 40) {
    float in = row_come(y);
    if (in < 1) { move(v, (1 - in) * 90, 0); for (int i = 0; i < CORNERS; i++) v[i].color[0][3] *= in; }
    if ((image >> 20 & 15) == WORDS && y > chosen_row.top && y < chosen_row.bottom) for (int i = 0; i < CORNERS; i++) v[i].color[0][0] = 0.05f, v[i].color[0][1] = 0.15f, v[i].color[0][2] = 0.55f;
  }
  return 0;
}
