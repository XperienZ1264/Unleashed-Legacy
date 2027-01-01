// What the port's own screens over the game's share (menu_sprites.h).
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "menu_sprites.h"

static float clamp01(float v) { return v < 0 ? 0 : v > 1 ? 1 : v; }

uint64_t menu_hash(const void *data, size_t size, uint64_t hash) {
  for (size_t i = 0; i < size; i++) hash = (hash ^ ((const uint8_t *)data)[i]) * 0x100000001b3ull;
  return hash;
}

// The sprite's canvas when it has to be drawn again, or 0.
UiCanvas *menu_sprite_renew(MenuSprite *s, uint64_t key, float w, float h, float scale) {
  float sizes[3] = {w, h, scale};
  key = menu_hash(sizes, sizeof sizes, key ^ 0xcbf29ce484222325ull);
  if (s->key == key && s->canvas.pixels) return 0;
  s->key = key, s->w = w, s->h = h;
  ui_canvas_size(&s->canvas, (int)ceilf(w * scale), (int)ceilf(h * scale));
  s->canvas.scale = scale;
  return s->canvas.pixels ? &s->canvas : 0;
}

// A pixel's four values, worked on at once.
typedef uint32_t Four __attribute__((vector_size(16)));
typedef uint8_t FourBytes __attribute__((vector_size(4)));
static inline Four four(const uint8_t *pixel) {
  FourBytes bytes;
  memcpy(&bytes, pixel, 4);
  return __builtin_convertvector(bytes, Four);
}

// Lays a sprite with its corner at x and y, `size` times as large, `alpha` of it showing and
// `light` added to it. Only the lines from `high` to `low` of the picture are drawn on.
void menu_sprite_lay(UiCanvas *to, const MenuSprite *s, float x, float y, float scale, float size, float alpha, float light) {
  const UiCanvas *from = &s->canvas;
  if (!from->pixels || alpha <= 0.004f) return;
  uint32_t part = (uint32_t)(clamp01(alpha) * 256), more = (uint32_t)(clamp01(light) * 256);
  int left = (int)lrintf(x * scale), top = (int)lrintf(y * scale), w = from->width, h = from->height, whole = fabsf(size - 1) < 0.002f;
  if (!whole) w = (int)((float)w * size), h = (int)((float)h * size);
  int x0 = left < 0 ? -left : 0, x1 = left + w > to->width ? to->width - left : w;
  uint32_t step = (uint32_t)(65536 / size);
  for (int row = top < 0 ? -top : 0; row < h && top + row < to->height; row++) {
    uint8_t *out = to->pixels + ((size_t)(top + row) * to->width + left + x0) * 4;
    uint32_t v = whole ? (uint32_t)row << 16 : (uint32_t)row * step;
    int v0 = (int)(v >> 16), v1 = v0 + 1 < from->height ? v0 + 1 : v0;
    uint32_t fv = v >> 8 & 255;
    if (v0 >= from->height) break;
    const uint8_t *upper = from->pixels + (size_t)v0 * from->width * 4, *under = from->pixels + (size_t)v1 * from->width * 4;
    for (int i = x0; i < x1; i++, out += 4) {
      Four c;
      if (whole) {
        const uint8_t *p = upper + (size_t)i * 4;
        if (!p[3]) continue;
        if (p[3] == 255 && part == 256 && !more) { memcpy(out, p, 4); continue; }
        c = four(p);
      } else {
        uint32_t u = (uint32_t)i * step;
        int u0 = (int)(u >> 16), u1 = u0 + 1 < from->width ? u0 + 1 : u0;
        uint32_t fu = u >> 8 & 255;
        if (u0 >= from->width) break;
        c = ((four(upper + u0 * 4) * (256 - fu) + four(upper + u1 * 4) * fu) * (256 - fv) + (four(under + u0 * 4) * (256 - fu) + four(under + u1 * 4) * fu) * fv) >> 16;
        if (!c[3]) continue;
      }
      if (more) c += ((c[3] - c) * more >> 8) & (Four){~0u, ~0u, ~0u, 0};
      c = c * part >> 8;
      uint32_t keep = 256 - c[3] - (c[3] >> 7);
      Four sum = c + (four(out) * keep >> 8), over = (Four)(sum > 255);
      FourBytes bytes = __builtin_convertvector((sum & ~over) | (over & 255), FourBytes);
      memcpy(out, &bytes, 4);
    }
  }
}

// Writes a word, narrowed until it fits in `most`.
float menu_words(UiCanvas *c, float x, float y, const char *text, float size, float most, int align, uint32_t color, uint32_t outline, float outline_width, int japanese) {
  UiTextStyle style = {.size = size, .bold = 1, .color = color, .outline = outline, .outline_width = outline_width, .align = align, .japanese = japanese};
  float wide = ui_text_width(text, &style);
  if (most > 0 && wide > most) style.condensed = 1, wide = ui_text_width(text, &style);
  if (most > 0 && wide > most) style.size *= most / wide;
  return ui_text(c, x, y, text, &style);
}
