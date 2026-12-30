// The sign that says he can become Super Sonic (super_ready.h): the seven emeralds in a ring of
// gold, and by it the button of the controller in use, or its key. Both are drawn here, with
// shapes, and laid over the finished picture, with the game's counters.
#include "super_ready.h"

#include <math.h>
#include <string.h>

#include "gx.h"
#include "key_map.h"
#include "pad_icons.h"
#include "ui_canvas.h"

enum { WIDE = 256, HIGH = 128, SHARP = 2, ROUND = 48, GEM = 8 };
// Where the middle of the emeralds is on the screen, from -1 to 1 each way, under the clock's, and half its height.
static const float SIGN_X = -0.823f, SIGN_Y = 0.35f, SIGN_SIZE = 0.08f, COMES = 0.3f, GOES = 0.15f, AWAY = 1;

static float shown, turning;
static int wanted;

static void disc(UiCanvas *c, float x, float y, float r, uint32_t top, uint32_t bottom) { ui_fill_box(c, x - r, y - r, 2 * r, 2 * r, r, top, bottom); }

// An emerald seen from ahead: eight sides, a flat top, and light on one half of it.
static void gem(UiCanvas *c, float x, float y, float r, uint32_t light, uint32_t color, uint32_t dark) {
  static const float side[GEM][2] = {{-0.42f, -1}, {0.42f, -1}, {0.95f, -0.45f}, {0.95f, 0.4f}, {0.42f, 1}, {-0.42f, 1}, {-0.95f, 0.4f}, {-0.95f, -0.45f}};
  UiPoint around[GEM], in[GEM], table[GEM];
  for (int i = 0; i < GEM; i++) {
    around[i] = (UiPoint){x + side[i][0] * (r + 2.6f), y + side[i][1] * (r + 2.6f)}, in[i] = (UiPoint){x + side[i][0] * r, y + side[i][1] * r};
    table[i] = (UiPoint){x + side[i][0] * r * 0.55f, y + side[i][1] * r * 0.55f};
  }
  ui_fill_shape(c, around, GEM, 1.5f, UI_RGBA(255, 255, 255, 255), UI_RGBA(232, 236, 244, 255));
  ui_fill_shape(c, in, GEM, 0.5f, color, dark);
  const UiPoint lit[4] = {in[7], in[0], table[0], table[7]}, top[4] = {in[0], in[1], table[1], table[0]}, low[4] = {in[3], in[4], table[4], table[3]};
  ui_fill_shape(c, lit, 4, 0, light, light), ui_fill_shape(c, top, 4, 0, light, color), ui_fill_shape(c, low, 4, 0, dark, dark);
  ui_fill_shape(c, table, GEM, 0.5f, light, color);
}

static void draw_picture(void) {
  static UiCanvas c;
  ui_canvas_size(&c, WIDE * SHARP, HIGH * SHARP);
  c.scale = SHARP;
  disc(&c, 64, 64, 63, UI_RGBA(0x4a, 0x28, 0, 255), UI_RGBA(0x30, 0x18, 0, 255));
  disc(&c, 64, 64, 61, UI_RGBA(0xff, 0xf3, 0xa0, 255), UI_RGBA(0xd8, 0x86, 0x08, 255));
  disc(&c, 64, 64, 56.5f, UI_RGBA(0xe0, 0x92, 0x10, 255), UI_RGBA(0xff, 0xe0, 0x60, 255));
  disc(&c, 64, 64, 52.5f, UI_RGBA(0x4a, 0x28, 0, 255), UI_RGBA(0x30, 0x18, 0, 255));
  disc(&c, 64, 64, 51, UI_RGBA(0x10, 0x14, 0x30, 255), UI_RGBA(0x26, 0x2e, 0x5c, 255));
  static const struct { float x, y; uint32_t light, color, dark; } gems[] = {
    {64, 30, UI_RGBA(255, 150, 150, 255), UI_RGBA(232, 28, 36, 255), UI_RGBA(140, 0, 16, 255)},
    {34.5f, 47, UI_RGBA(150, 180, 255, 255), UI_RGBA(36, 72, 236, 255), UI_RGBA(10, 24, 140, 255)},
    {93.5f, 47, UI_RGBA(170, 255, 170, 255), UI_RGBA(30, 200, 62, 255), UI_RGBA(0, 110, 30, 255)},
    {64, 64, UI_RGBA(255, 250, 180, 255), UI_RGBA(255, 208, 20, 255), UI_RGBA(196, 128, 0, 255)},
    {34.5f, 81, UI_RGBA(255, 170, 255, 255), UI_RGBA(214, 40, 220, 255), UI_RGBA(122, 8, 136, 255)},
    {93.5f, 81, UI_RGBA(190, 255, 255, 255), UI_RGBA(40, 206, 236, 255), UI_RGBA(0, 118, 156, 255)},
    {64, 98, UI_RGBA(255, 255, 255, 255), UI_RGBA(186, 194, 206, 255), UI_RGBA(108, 116, 132, 255)},
  };
  for (unsigned i = 0; i < sizeof gems / sizeof *gems; i++) gem(&c, gems[i].x, gems[i].y, 12.5f, gems[i].light, gems[i].color, gems[i].dark);
  pad_icons_draw_top(&c, 136, 64, 84);
  gx_extra_picture(GX_EXTRA_SIGN, WIDE * SHARP, HIGH * SHARP, c.pixels);
}

void super_ready_at(int ready, float seconds) {
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  shown += ready ? seconds / COMES : -seconds / GOES;
  shown = shown < 0 ? 0 : shown > 1 ? 1 : shown;
  turning += seconds;
  turning = fmodf(turning, 60);
  wanted = shown > 0;
}

void super_ready_drawn(void) {
  static int drawn = -1;
  static uint32_t keys;
  if (!wanted) return;
  wanted = 0;  // Once a frame, and not in the pause menu.
  const int set = pad_icons_set(pad_icons_style_now());
  if (set != drawn || (pad_icons_keys_now() && keys != key_map_serial())) draw_picture(), drawn = set, keys = key_map_serial();
  float lens[2];
  gx_extra_draw(GX_EXTRA_SIGN, 0, 0);  // To know the camera's lens.
  if (!gx_extra_lens(lens)) return;
  static const float corner[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  // It grows past its size as it comes, and then swells a little, slowly.
  const float past = shown - 1, comes = 1 + 2.7f * past * past * past + 1.7f * past * past, size = SIGN_SIZE * comes * (1 + 0.035f * sinf(turning * 5));
  Vertex vertices[6];
  memset(vertices, 0, sizeof vertices);
  for (int i = 0; i < 6; i++) {
    Vertex *v = &vertices[i];
    v->position[0] = (SIGN_X / lens[0] + (corner[i][0] * WIDE / HIGH * 2 - 1) * size / lens[1]) * AWAY;
    v->position[1] = (SIGN_Y + (1 - corner[i][1] * 2) * size) / lens[1] * AWAY;
    v->position[2] = -AWAY;
    v->uv[0][0] = corner[i][0], v->uv[0][1] = corner[i][1];
    for (int k = 0; k < 4; k++) v->color[0][k] = fminf(1, shown * 2);
  }
  gx_extra_draw(GX_EXTRA_SIGN, vertices, 6);
}
