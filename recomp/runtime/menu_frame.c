// The frame of the port's own full screens (menu_frame.h).
#include <math.h>
#include <string.h>

#include "menu_frame.h"
#include "title_letters.h"

#define HUE(r, g, b, a) hue(UI_RGBA(r, g, b, a))
#define WHITE UI_RGBA(0xff, 0xff, 0xff, 0xff)
#define EDGE HUE(0x04, 0x14, 0x48, 0xff)

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

// Lays a color over a pixel of a canvas.
static void dot(UiCanvas *c, int px, int py, uint32_t color, float much) {
  uint8_t *p = c->pixels + ((size_t)py * c->width + px) * 4;
  const float a = clamp01(much) * (float)(color & 255) / 255;
  for (int i = 0; i < 3; i++) p[i] = (uint8_t)((float)(color >> (24 - 8 * i) & 255) * a + (float)p[i] * (1 - a) + 0.5f);
  p[3] = (uint8_t)(255 * a + (float)p[3] * (1 - a) + 0.5f);
}
static uint32_t between(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int i = 0; i < 32; i += 8) out |= (uint32_t)((float)(a >> i & 255) * (1 - clamp01(t)) + (float)(b >> i & 255) * clamp01(t) + 0.5f) << i;
  return out;
}

// The pane across the top of the screen, or the one along its bottom, with the edge of a great wheel.
float menu_arc_edge(float x, float wide, int below) {
  const float far = (x - wide / 2) / 910;
  return (below ? 104 : 132) - (below ? 44 : 62) * far * far;
}
void menu_arc(UiCanvas *c, float all, int below, MenuHue *hue) {
  const float scale = c->scale;
  const uint32_t deep = HUE(0x02, 0x0c, 0x34, 0xf0), glass = HUE(0x0c, 0x4c, 0xb4, 0xe0), rim = HUE(0xb4, 0xec, 0xff, 0xff), line = HUE(0x3c, 0x9c, 0xf4, 0xff), glow = HUE(0x2c, 0x9c, 0xff, 0xff);
  for (int px = 0; px < c->width; px++) {
    const float x = ((float)px + 0.5f) / scale, edge = menu_arc_edge(x, all, below), side = fabsf(x - all / 2) / (all / 2);
    const float notch = fmodf(fabsf(x - all / 2) + 3, 16), wide = fmodf(fabsf(x - all / 2) + 60, 240);
    for (int row = 0; row < c->height; row++) {
      const float y = ((float)row + 0.5f) / scale, d = edge - y;
      const int py = below ? c->height - 1 - row : row;
      if (d < 0) { dot(c, px, py, glow, 0.55f * expf(d / 7) + 0.18f * expf(d / 22)); if (d > -1.5f) dot(c, px, py, rim, clamp01(0.5f + d * scale)); continue; }
      dot(c, px, py, between(glass, deep, d / 92), 1);
      dot(c, px, py, line, 0.5f * expf(-d / 12));
      dot(c, px, py, rim, clamp01((4.5f - d) * scale));
      dot(c, px, py, line, clamp01((1.6f - fabsf(d - 13)) * scale) * 0.9f);
      if (notch < 6) dot(c, px, py, line, clamp01((3.4f - fabsf(d - 22)) * scale) * clamp01((3 - fabsf(notch - 3)) * scale) * 0.6f);
      if (wide < 120) dot(c, px, py, rim, clamp01((1.8f - fabsf(d - 31)) * scale) * 0.55f * (1 - 0.6f * side));
    }
  }
}

void menu_title(UiCanvas *c, const char *text, MenuHue *hue) {
  MenuWord word;
  if (!title_letters_spell(text, &word)) return;
  const float scale = c->scale, wide = (float)c->width / scale, high = (float)c->height / scale, size = fminf(1.25f, (wide - 40) / word.wide), fine = scale * size;
  const uint32_t glow = HUE(0x3c, 0xb4, 0xff, 0xff), light = HUE(0xd8, 0xf0, 0xff, 0xff), middle = HUE(0x9c, 0xd4, 0xff, 0xff), low = HUE(0x4c, 0x9c, 0xf4, 0xff), last = HUE(0xa4, 0xe0, 0xff, 0xff);
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / scale - wide / 2) / size + word.wide / 2, y = (((float)py + 0.5f) / scale - high / 2) / size + TITLE_LETTERS_HIGH / 2.0f;
    const float away = title_letters_away(&word, x, y), out = fmaxf(away - 6, 0);
    if (away > 40) continue;
    dot(c, px, py, glow, 0.8f * expf(-out / 2.4f) + 0.35f * clamp01(1 - out / 26) * expf(-out / 9));
    dot(c, px, py, EDGE, clamp01(0.5f + (6 - away) * fine));
    const uint32_t face = y < 15 ? between(WHITE, light, y / 15) : y < 20.5f ? between(light, middle, (y - 15) / 5.5f) : between(low, last, (y - 21) / 21);
    dot(c, px, py, between(face, WHITE, 0.5f * clamp01(1 + away / 2)), clamp01(0.5f - away * fine));
  }
}

// A soft light that runs along an edge.
void menu_gleam(UiCanvas *c, MenuHue *hue) {
  const float scale = c->scale;
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = (((float)px + 0.5f) / scale - 130) / 130, y = (((float)py + 0.5f) / scale - 12) / 12, along = clamp01(1 - x * x);
    dot(c, px, py, WHITE, along * along * expf(-y * y * 14)), dot(c, px, py, HUE(0x6c, 0xd4, 0xff, 0xff), 0.5f * along * along * expf(-y * y * 3) * (1 - y * y));
  }
}

void menu_shade(UiCanvas *c, uint32_t color, float much) {
  const uint32_t a = (uint32_t)((float)(color & 255) * clamp01(much) + 0.5f);
  uint8_t one[4] = {(uint8_t)((color >> 24) * a / 255), (uint8_t)((color >> 16 & 255) * a / 255), (uint8_t)((color >> 8 & 255) * a / 255), (uint8_t)a};
  uint32_t pixel, *to = (uint32_t *)(void *)c->pixels;
  memcpy(&pixel, one, 4);
  for (size_t i = 0, all = (size_t)c->width * (size_t)c->height; i < all; i++) to[i] = pixel;
}

// What can be chosen: lit, or of dark glass.
void menu_plate(UiCanvas *c, float x, float y, float w, float h, float radius, int bright) {
  if (bright) {
    ui_fill_box(c, x, y, w, h, radius, UI_RGBA(0x5a, 0x96, 0xf8, 0xff), UI_RGBA(0xbc, 0xee, 0xff, 0xff));
    ui_fill_box(c, x + 2, y + 2, w - 4, h * 0.42f, radius - 1, WHITE, UI_RGBA(0x7c, 0xb0, 0xfc, 0xff));
    ui_line_box(c, x, y, w, h, radius, 3, WHITE);
  } else {
    ui_fill_box(c, x, y, w, h, radius, UI_RGBA(0x24, 0x54, 0xb4, 0xd0), UI_RGBA(0x0c, 0x2c, 0x74, 0xe0));
    ui_fill_box(c, x + 3, y + 3, w - 6, h * 0.34f, radius - 2, UI_RGBA(0x8c, 0xc4, 0xff, 0x48), UI_RGBA(0x5c, 0x9c, 0xf0, 0x0c));
    ui_line_box(c, x, y, w, h, radius, 2, UI_RGBA(0x5c, 0xa0, 0xec, 0xff));
  }
}

// A light around something.
void menu_glow(UiCanvas *c, float x, float y, float w, float h, float radius, float much) {
  for (int i = 0; i < 6; i++) {
    const float out = 2 + (float)i * 2.2f;
    ui_line_box(c, x - out, y - out, w + 2 * out, h + 2 * out, radius + out, 2.6f, UI_RGBA(0x3c, 0xb4, 0xff, (uint32_t)(200 * clamp01(much) * (1 - (float)i / 6) * (1 - (float)i / 6))));
  }
}

void menu_glow_leaning(UiCanvas *c, float w, float h, float slant, float round, MenuHue *hue) {
  const uint32_t color = HUE(0x3c, 0xb4, 0xff, 0xff);
  // The plate's corners, in from its edge by what they are rounded.
  const float corner[4][2] = {{slant + round, round}, {w - round, round}, {w - slant - round, h - round}, {round, h - round}};
  for (int py = 0; py < c->height; py++) for (int px = 0; px < c->width; px++) {
    const float x = ((float)px + 0.5f) / c->scale - MENU_GLOW, y = ((float)py + 0.5f) / c->scale - MENU_GLOW;
    float nearest = 1e9f;
    int inside = 1;
    for (int i = 0; i < 4; i++) {
      const float *a = corner[i], *b = corner[(i + 1) & 3], ex = b[0] - a[0], ey = b[1] - a[1], dx = x - a[0], dy = y - a[1];
      const float along = clamp01((dx * ex + dy * ey) / (ex * ex + ey * ey)), ox = dx - ex * along, oy = dy - ey * along;
      nearest = fminf(nearest, ox * ox + oy * oy);
      if (ex * dy - ey * dx < 0) inside = 0;
    }
    const float out = inside ? 0 : fmaxf(sqrtf(nearest) - round, 0);
    if (out < MENU_GLOW) dot(c, px, py, color, (0.75f * expf(-out / 3.2f) + 0.3f * expf(-out / 9)) * clamp01(1 - out / (MENU_GLOW - 2)));
  }
}
