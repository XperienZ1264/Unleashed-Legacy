// The pictures of the map's screens (map_art.h). Everything is in shares of a size, so it is as
// sharp as the window.
#include <math.h>

#include "map_art.h"

#define C(r, g, b) UI_RGBA(0x##r, 0x##g, 0x##b, 0xff)
static const uint32_t WHITE = UI_RGBA(0xff, 0xff, 0xff, 0xff), GOLD = UI_RGBA(0xff, 0xd2, 0x5c, 0xff);

// What is being drawn, with its middle at 0, 0 and its edge at 1.
typedef struct { UiCanvas *c; float x, y, r; } Pen;
static void shape(Pen p, const float *at, int count, float round, uint32_t top, uint32_t bottom) {
  UiPoint q[24];
  for (int i = 0; i < count && i < 24; i++) q[i] = (UiPoint){p.x + at[i * 2] * p.r, p.y + at[i * 2 + 1] * p.r};
  ui_fill_shape(p.c, q, count, round * p.r, top, bottom);
}
#define SHAPE(p, top, bottom, ...) do { const float at_[] = {__VA_ARGS__}; shape(p, at_, sizeof at_ / sizeof *at_ / 2, 0.02f, top, bottom); } while (0)
static void box(Pen p, float x, float y, float w, float h, float round, uint32_t top, uint32_t bottom) { ui_fill_box(p.c, p.x + x * p.r, p.y + y * p.r, w * p.r, h * p.r, round * p.r, top, bottom); }
static void line(Pen p, float x0, float y0, float x1, float y1, float thick, uint32_t color) { ui_line(p.c, p.x + x0 * p.r, p.y + y0 * p.r, p.x + x1 * p.r, p.y + y1 * p.r, thick * p.r, color); }
static void disc(Pen p, float x, float y, float r, uint32_t top, uint32_t bottom) { box(p, x - r, y - r, 2 * r, 2 * r, r, top, bottom); }
static void arc(Pen p, float x, float y, float r, float from, float to, float thick, uint32_t color) {
  enum { STEPS = 14 };
  for (int i = 0; i < STEPS; i++) {
    float a = from + (to - from) * (float)i / STEPS, b = from + (to - from) * (float)(i + 1) / STEPS;
    line(p, x + cosf(a) * r, y + sinf(a) * r, x + cosf(b) * r, y + sinf(b) * r, thick, color);
  }
}
static void palm(Pen p, float x, float y, float k, uint32_t trunk, uint32_t leaf) {
  line(p, x, y, x + 0.06f * k, y - 0.45f * k, 0.1f * k, trunk), line(p, x + 0.06f * k, y - 0.45f * k, x + 0.18f * k, y - 0.85f * k, 0.09f * k, trunk);
  static const float tip[6][2] = {{-0.5f, -0.02f}, {-0.42f, -0.34f}, {-0.05f, -0.42f}, {0.36f, -0.34f}, {0.5f, 0.02f}, {0.02f, 0.3f}};
  for (int i = 0; i < 6; i++) {
    float tx = x + (0.18f + tip[i][0]) * k, ty = y + (-0.85f + tip[i][1]) * k, mx = x + (0.18f + tip[i][0] * 0.5f) * k, my = y + (-0.95f + tip[i][1] * 0.6f) * k;
    line(p, x + 0.18f * k, y - 0.85f * k, mx, my, 0.12f * k, leaf), line(p, mx, my, tx, ty, 0.08f * k, leaf);
  }
}
static void gear(Pen p, float x, float y, float r, uint32_t color, uint32_t hole) {
  for (int i = 0; i < 8; i++) {
    float a = (float)i * 0.7853982f + 0.39f;
    line(p, x + cosf(a) * r * 0.6f, y + sinf(a) * r * 0.6f, x + cosf(a) * r, y + sinf(a) * r, r * 0.36f, color);
  }
  disc(p, x, y, r * 0.8f, color, color), disc(p, x, y, r * 0.36f, hole, hole);
}
static void pagoda(Pen p, float x, float y, float k, uint32_t roof, uint32_t wall) {
  for (int i = 0; i < 3; i++) {
    float w = (0.62f - 0.13f * (float)i) * k, t = y - (float)(i + 1) * 0.42f * k;
    box(p, x - w * 0.62f, t + 0.12f * k, w * 1.24f, 0.32f * k, 0, wall, wall);
    SHAPE(p, roof, roof, x - w * 0.45f, t - 0.08f * k, x + w * 0.45f, t - 0.08f * k, x + w * 1.15f, t + 0.16f * k, x - w * 1.15f, t + 0.16f * k);
  }
  line(p, x, y - 1.36f * k, x, y - 1.62f * k, 0.07f * k, roof);
}
static void acacia(Pen p, float x, float y, float k, uint32_t trunk, uint32_t leaf) {
  line(p, x, y, x, y - 0.5f * k, 0.11f * k, trunk), line(p, x, y - 0.4f * k, x - 0.34f * k, y - 0.82f * k, 0.08f * k, trunk), line(p, x, y - 0.4f * k, x + 0.34f * k, y - 0.82f * k, 0.08f * k, trunk);
  box(p, x - 0.72f * k, y - 1.02f * k, 1.44f * k, 0.28f * k, 0.14f * k, leaf, leaf), box(p, x - 0.44f * k, y - 1.2f * k, 0.88f * k, 0.3f * k, 0.15f * k, leaf, leaf);
}
static void tower(Pen p, float x, float y, float k, uint32_t wall, uint32_t roof, uint32_t dial) {
  box(p, x - 0.24f * k, y - 1.1f * k, 0.48f * k, 1.1f * k, 0, wall, wall), box(p, x - 0.3f * k, y - 1.16f * k, 0.6f * k, 0.12f * k, 0, roof, roof);
  SHAPE(p, roof, roof, x - 0.27f * k, y - 1.16f * k, x, y - 1.72f * k, x + 0.27f * k, y - 1.16f * k);
  disc(p, x, y - 0.84f * k, 0.17f * k, dial, dial), line(p, x, y - 0.84f * k, x, y - 0.95f * k, 0.035f * k, roof), line(p, x, y - 0.84f * k, x + 0.08f * k, y - 0.8f * k, 0.035f * k, roof);
}
static void dome(Pen p, float x, float y, float k, uint32_t wall, uint32_t top) {
  disc(p, x, y - 0.62f * k, 0.4f * k, top, top), box(p, x - 0.46f * k, y - 0.56f * k, 0.92f * k, 0.56f * k, 0, wall, wall), line(p, x, y - 1 * k, x, y - 1.2f * k, 0.06f * k, top);
}
static void windmill(Pen p, float x, float y, float k, uint32_t wall, uint32_t roof) {
  SHAPE(p, wall, wall, x - 0.2f * k, y - 0.8f * k, x + 0.2f * k, y - 0.8f * k, x + 0.28f * k, y, x - 0.28f * k, y);
  SHAPE(p, roof, roof, x - 0.26f * k, y - 0.78f * k, x, y - 1.1f * k, x + 0.26f * k, y - 0.78f * k);
  for (int i = 0; i < 6; i++) { float a = (float)i * 1.0471976f + 0.3f; line(p, x, y - 0.8f * k, x + cosf(a) * 0.52f * k, y - 0.8f * k + sinf(a) * 0.52f * k, 0.045f * k, roof); }
}

// ---- The countries' flags, on a ball of glass as on the game's globe. Each is a color for every
// point of it, with its middle at 0, 0 and its edge at 1, so they are sharp at any size.
typedef struct { float r, g, b; } Paint;
#define P(r, g, b) (Paint){0x##r, 0x##g, 0x##b}
static float sq(float v) { return v * v; }
static int oval(float x, float y, float cx, float cy, float rx, float ry) { return sq((x - cx) / rx) + sq((y - cy) / ry) < 1; }
static int ring(float x, float y, float cx, float cy, float r, float thick) { return fabsf(hypotf(x - cx, y - cy) - r) < thick / 2; }
static int stroke(float x, float y, float x0, float y0, float x1, float y1, float thick) {
  const float dx = x1 - x0, dy = y1 - y0, at = fmaxf(0, fminf(1, ((x - x0) * dx + (y - y0) * dy) / (dx * dx + dy * dy)));
  return hypotf(x - x0 - dx * at, y - y0 - dy * at) < thick / 2;
}
static int within(float x, float y, const float *at, int count) {
  int in = 0;
  for (int i = 0, j = count - 1; i < count; j = i++)
    if ((at[i * 2 + 1] > y) != (at[j * 2 + 1] > y) && x < (at[j * 2] - at[i * 2]) * (y - at[i * 2 + 1]) / (at[j * 2 + 1] - at[i * 2 + 1]) + at[i * 2]) in = !in;
  return in;
}
#define WITHIN(x, y, ...) ({ static const float at_[] = {__VA_ARGS__}; within(x, y, at_, sizeof at_ / sizeof *at_ / 2); })

static Paint flag(int country, float x, float y) {
  const float m = fabsf(x);  // Most are the same on both sides.
  switch (country) {
  case ART_APOTOS: {  // An anchor beside blue and white stripes.
    const Paint blue = P(0c, 14, 8c), white = P(fc, fc, ff);
    const float ax = x + 0.38f, am = fabsf(ax);
    if (x < 0.1f) {
      if (ring(ax, y, 0, -0.47f, 0.1f, 0.08f) || stroke(ax, y, 0, -0.38f, 0, 0.36f, 0.12f) || stroke(am, y, 0, -0.22f, 0.22f, -0.22f, 0.1f)) return white;
      if (y > -0.02f && ring(ax, y, 0, -0.02f, 0.37f, 0.11f)) return white;
      if (WITHIN(am, y, 0.24f, 0.06f, 0.5f, -0.02f, 0.42f, 0.24f)) return white;
      return blue;
    }
    return (int)floorf((y + 1) / 0.2858f) % 2 ? blue : white;
  }
  case ART_MAZURI: {  // A tree on the plain.
    const Paint green = P(04, 6c, 34);
    if (oval(x, y, 0, -0.36f, 0.5f, 0.17f) || oval(m, y, 0.3f, -0.24f, 0.26f, 0.11f) || oval(x, y, 0, -0.5f, 0.3f, 0.12f)) return P(1c, 84, 4c);
    if (y > -0.3f && y < 0.46f && m < 0.075f + 0.09f * sq(fmaxf(y, 0) / 0.46f)) return green;
    if (stroke(m, y, 0.02f, 0.02f, 0.26f, -0.24f, 0.07f)) return green;
    return y < -0.16f ? P(fc, fc, f8) : y < 0.42f ? P(f0, c4, 14) : green;
  }
  case ART_ADABAT: {  // The curl of a wave of snow, between two stars.
    const Paint red = P(d4, 0c, 1c), white = P(fc, fc, ff);
    if (y < -0.6f || y > 0.64f) return red;
    if (y < -0.46f || y > 0.5f) return white;
    const float angle = atan2f(y + 0.04f, x);
    if (ring(x, y, 0, -0.04f, 0.23f, 0.13f) && !(angle > 1.25f && angle < 2.9f)) return white;
    if (oval(x, y, 0.08f, 0.18f, 0.065f, 0.065f) || oval(x, y, -0.225f, 0.02f, 0.065f, 0.065f)) return white;
    if (oval(m, y, 0.62f, 0.02f, 0.1f, 0.1f)) return red;
    return P(0c, 1c, 84);
  }
  case ART_SPAGONIA: {  // A crest between branches of laurel.
    if (x < -0.42f) return P(10, 34, 84);
    if (x < -0.36f) return P(d4, dc, ec);
    const float cx = x - 0.24f, cm = fabsf(cx);
    if (WITHIN(cm, y, 0, -0.5f, 0.24f, -0.42f, 0.24f, 0.02f, 0.15f, 0.2f, 0, 0.32f)) {
      if (!WITHIN(cm, y, 0, -0.44f, 0.18f, -0.37f, 0.18f, 0, 0.11f, 0.15f, 0, 0.25f)) return P(e8, b0, 34);
      if (stroke(cx, y, 0, -0.3f, 0, 0.12f, 0.07f) || stroke(cm, y, 0, -0.14f, 0.12f, -0.14f, 0.07f)) return P(ff, dc, 6c);
      return P(b4, 24, 24);
    }
    if (ring(cx, y, 0, 0.02f, 0.44f, 0.05f) && y > -0.3f) return P(1c, 6c, 34);
    for (int i = 0; i < 6; i++) {
      const float a = 1.3f - 0.32f * (float)i, lx = cosf(a) * 0.44f, ly = 0.02f + sinf(a) * 0.44f, out = i % 2 ? 0.06f : -0.06f, dx = cm - lx - cosf(a) * out, dy = y - ly - sinf(a) * out;
      const float t = a - 1.1f, u = dx * cosf(t) + dy * sinf(t), v = -dx * sinf(t) + dy * cosf(t);
      if (sq(u / 0.055f) + sq(v / 0.1f) < 1) return P(2c, 8c, 3c);
    }
    return P(f8, fa, ff);
  }
  case ART_CHUN_NAN: {  // A golden bird with its wings spread.
    const Paint gold = P(ff, dc, 1c);
    if (WITHIN(m, y, 0, -0.06f, 0.2f, -0.2f, 0.52f, -0.42f, 0.97f, -0.62f, 1, -0.3f, 0.86f, -0.12f, 0.8f, -0.16f, 0.7f, 0.04f, 0.6f, 0, 0.46f, 0.18f, 0.36f, 0.12f, 0.2f, 0.26f, 0, 0.24f)) return gold;
    if (oval(x, y, 0, -0.46f, 0.1f, 0.12f) || oval(x, y, 0, 0.02f, 0.13f, 0.36f) || WITHIN(m, y, 0, -0.76f, 0.07f, -0.52f, 0, -0.5f)) return gold;
    if (stroke(x, y, 0, 0.2f, 0, 0.84f, 0.09f) || stroke(m, y, 0.03f, 0.3f, 0.22f, 0.58f, 0.08f)) return gold;
    if ((ring(m, y, 0.3f, 0.6f, 0.1f, 0.075f) && y > 0.52f) || oval(m, y, 0.4f, 0.56f, 0.055f, 0.055f)) return gold;
    return P(dc, 10, 14);
  }
  case ART_SHAMAR: {  // A sun in a red wedge.
    if (x < 0.42f && fabsf(y) < (0.42f - x) * 0.62f) {
      const float sx = x + 0.44f, r = hypotf(sx, y), a = atan2f(y, sx);
      if (r > 0.22f && r < 0.31f) return P(ff, ff, ff);
      if (r < 0.13f + 0.045f * cosf(a * 8)) return P(ff, ff, ff);
      return P(e4, 10, 24);
    }
    return y < -0.36f || y > 0.36f ? P(0c, 94, 44) : P(fc, fc, fc);
  }
  case ART_HOLOSKA: {  // A star over the sea.
    const float a = atan2f(x, -(y + 0.36f)), r = hypotf(x, y + 0.36f), part = fabsf(fmodf(a + 6.2831853f + 0.6283185f, 1.2566371f) - 0.6283185f);
    const float tip = 0.44f, dent_x = 0.14f, dent_y = 0.1017f;  // From a tip to the dent beside it.
    if ((r * cosf(part) - tip) * dent_y - (r * sinf(part)) * (dent_x - tip) < 0) return P(ff, ff, ff);
    if (y < 0.06f) return P(1c, 94, ec);
    return y < 0.13f ? P(0c, 5c, b4) : P(fc, fd, ff);
  }
  case ART_EGGMANLAND: {  // Its owner.
    const Paint dark = P(14, 10, 14), pale = P(d4, d4, dc);
    if (stroke(m, y, 0.16f, -0.12f, 0.26f, -0.17f, 0.13f)) return P(ff, ff, ff);
    if (oval(m, y, 0.24f, -0.15f, 0.2f, 0.14f)) return dark;
    if (oval(x, y, 0, 0.08f, 0.13f, 0.16f)) return P(8c, 8c, 98);
    if (WITHIN(m, y, 0.03f, 0.12f, 0.3f, -0.02f, 0.62f, -0.02f, 0.98f, -0.26f, 0.88f, 0.02f, 0.97f, 0.1f, 0.76f, 0.18f, 0.8f, 0.3f, 0.58f, 0.3f, 0.52f, 0.44f, 0.34f, 0.34f, 0.2f, 0.42f, 0, 0.26f)) return dark;
    if (oval(x, y, 0, 0.42f, 0.3f, 0.16f)) return y < 0.42f ? pale : P(84, 84, 90);
    if (oval(x, y, 0, -0.18f, 0.5f, 0.52f)) return y < -0.34f ? P(6c, 6c, 78) : pale;
    return P(b8, 0c, 18);
  }
  default:  // One still unknown.
    if ((ring(x, y, 0, -0.2f, 0.26f, 0.17f) && !(x < 0 && y > -0.2f)) || stroke(x, y, 0, 0.02f, 0, 0.22f, 0.17f) || oval(x, y, 0, 0.5f, 0.11f, 0.11f)) return P(d4, e4, ff);
    return P(3c, 50, 7c);
  }
}

void map_art_sign(UiCanvas *c, int country, float x, float y, float r) {
  enum { FINE = 4 };
  const float scale = c->scale > 0 ? c->scale : 1, cx = x * scale, cy = y * scale, size = r * scale, reach = size * 1.22f;
  for (int py = (int)fmaxf(0, cy - reach); py < c->height && (float)py < cy + reach; py++) for (int px = (int)fmaxf(0, cx - reach); px < c->width && (float)px < cx + reach; px++) {
    const float u = ((float)px + 0.5f - cx) / size, v = ((float)py + 0.5f - cy) / size, away = hypotf(u, v), edge = fmaxf(0, fminf(1, (1 - away) * size + 0.5f));
    // The shade it throws.
    float alpha = 0.55f * fmaxf(0, fminf(1, (1.14f - hypotf(u, v - 0.09f)) / 0.16f));
    Paint p = {0, 4, 20};
    if (edge > 0) {
      Paint f = {0, 0, 0};
      for (int i = 0; i < FINE * FINE; i++) {
        float su = u + (((float)(i % FINE) + 0.5f) / FINE - 0.5f) / size, sv = v + (((float)(i / FINE) + 0.5f) / FINE - 0.5f) / size;
        const Paint one = flag(country, su / 0.93f, sv / 0.93f);
        f.r += one.r / (FINE * FINE), f.g += one.g / (FINE * FINE), f.b += one.b / (FINE * FINE);
      }
      // Round: darker towards its edge and below, with the light of a window over its top half.
      const float shade = 1 - 0.42f * powf(fminf(away, 1), 5) - 0.14f * fmaxf(0, v), top = sq(u / 0.74f) + sq((v + 0.5f) / 0.4f);
      const float gloss = fmaxf(0, fminf(1, (1 - top) * size * 0.2f)) * (0.5f - 0.42f * (v + 0.9f) / 0.8f), low = 0.22f * fmaxf(0, 1 - hypotf(u, v - 0.86f) / 0.6f);
      const float light = fmaxf(0, gloss) + low, rim = fmaxf(0, fminf(1, (away - 0.92f) * size + 0.5f));
      f.r = f.r * shade * (1 - light) + 255 * light, f.g = f.g * shade * (1 - light) + 255 * light, f.b = f.b * shade * (1 - light) + 255 * light;
      f.r += (0xd8 - f.r) * rim, f.g += (0xee - f.g) * rim, f.b += (0xff - f.b) * rim;
      p.r = p.r * alpha * (1 - edge) + f.r * edge, p.g = p.g * alpha * (1 - edge) + f.g * edge, p.b = p.b * alpha * (1 - edge) + f.b * edge, alpha = edge + alpha * (1 - edge);
    } else p.r *= alpha, p.g *= alpha, p.b *= alpha;
    uint8_t *o = c->pixels + ((size_t)py * (size_t)c->width + (size_t)px) * 4;
    o[0] = (uint8_t)fminf(255, p.r + o[0] * (1 - alpha) + 0.5f), o[1] = (uint8_t)fminf(255, p.g + o[1] * (1 - alpha) + 0.5f), o[2] = (uint8_t)fminf(255, p.b + o[2] * (1 - alpha) + 0.5f), o[3] = (uint8_t)fminf(255, alpha * 255 + o[3] * (1 - alpha) + 0.5f);
  }
}

void map_art_view(UiCanvas *c, int country, int when, float x, float y, float w, float h) {
  static const uint32_t sky[3][2] = {{C(1c, 7c, ec), C(b4, ec, ff)}, {C(06, 0c, 34), C(34, 44, 9c)}, {C(34, 04, 1c), C(e4, 4c, 2c)}};
  const int dark = when != ART_DAY;
  ui_fill_box(c, x, y, w, h, 10, sky[when][0], sky[when][1]);
  Pen p = {c, x + w / 2, y + h, h / 2};  // The ground is at 0 and the sky ends at -2.
  const float side = w / h;
  if (when == ART_DAY) {
    for (int i = 3; i >= 0; i--) disc(p, side * 0.5f, -1.5f, 0.19f + 0.09f * (float)i, UI_RGBA(0xff, 0xf4, 0xb4, i ? 0x30 : 0xff), UI_RGBA(0xff, 0xdc, 0x6c, i ? 0x30 : 0xff));
    for (int i = 0; i < 2; i++) box(p, -side * (i ? 0.1f : 0.8f), i ? -1.72f : -1.5f, 0.5f, 0.12f, 0.06f, UI_RGBA(0xff, 0xff, 0xff, 0xd0), UI_RGBA(0xff, 0xff, 0xff, 0xb0)), box(p, -side * (i ? 0.1f : 0.8f) + 0.12f, (i ? -1.72f : -1.5f) - 0.08f, 0.24f, 0.14f, 0.07f, UI_RGBA(0xff, 0xff, 0xff, 0xd0), UI_RGBA(0xff, 0xff, 0xff, 0xd0));
  } else {
    for (int i = 0; i < 22; i++) {
      float at = (float)((i * 61 + 17) % 97) / 97, up = (float)((i * 37 + 11) % 89) / 89, size = 0.012f + 0.012f * (float)(i % 3);
      disc(p, side * (1.84f * at - 0.92f), -1.9f + 1.1f * up, size, UI_RGBA(0xff, 0xff, 0xff, 0xc0), UI_RGBA(0xff, 0xff, 0xff, 0xc0));
    }
    const uint32_t moon = when == ART_BOSS ? C(ff, a4, 5c) : C(f4, f8, ff);
    disc(p, side * 0.48f, -1.46f, 0.36f, UI_RGBA(0xb4, 0xd0, 0xff, 0x28), UI_RGBA(0xb4, 0xd0, 0xff, 0x28)), disc(p, side * 0.48f, -1.46f, 0.26f, moon, moon);
    for (int i = 0; i < 3; i++) disc(p, side * 0.48f - 0.1f + 0.1f * (float)i, -1.52f + 0.08f * (float)(i * i % 3), 0.045f, UI_RGBA(0x8c, 0xa0, 0xd0, 0x70), UI_RGBA(0x8c, 0xa0, 0xd0, 0x70));
  }
  // Everything is in two shades: what is far and what is near.
#define T(day, night) (dark ? night : day)
  const float l = -side * 0.98f, wide = side * 1.96f;
  const uint32_t lit = C(ff, dc, 84);
  switch (country) {
  case ART_APOTOS: {
    const uint32_t wall = T(C(f8, fa, ff), C(4c, 5c, a4)), roof = T(C(2c, 74, dc), C(1c, 2c, 74)), sea = T(C(24, 9c, d4), C(14, 28, 64));
    windmill(p, -side * 0.42f, -0.62f, 0.9f, wall, roof);
    for (int i = 0; i < 5; i++) { float a = l + wide * (0.02f + 0.2f * (float)i), t = -0.5f - 0.16f * (float)(i * 2 % 3); box(p, a, t, wide * 0.17f, -t - 0.04f, 0.02f, wall, wall), box(p, a + wide * 0.05f, t + 0.12f, wide * 0.045f, 0.12f, 0.01f, dark ? lit : roof, dark ? lit : roof); }
    disc(p, l + wide * 0.505f, -0.66f, wide * 0.085f, roof, roof), box(p, l + wide * 0.42f, -0.66f, wide * 0.17f, 0.4f, 0, wall, wall);
    box(p, l, -0.24f, wide, 0.22f, 0.02f, sea, sea);
    break;
  }
  case ART_MAZURI: box(p, l, -0.42f, wide, 0.4f, 0.03f, T(C(e4, a4, 3c), C(54, 34, 4c)), T(C(b4, 6c, 24), C(24, 14, 34))), acacia(p, -side * 0.4f, -0.3f, 0.95f, T(C(6c, 3c, 1c), C(1c, 0c, 24)), T(C(3c, 84, 34), C(1c, 34, 3c))), acacia(p, side * 0.42f, -0.34f, 0.6f, T(C(6c, 3c, 1c), C(1c, 0c, 24)), T(C(4c, 94, 3c), C(24, 3c, 44))); break;
  case ART_HOLOSKA: {
    const uint32_t far = T(C(a4, d4, f4), C(44, 5c, a4)), near = T(C(f4, fc, ff), C(8c, a4, dc));
    if (dark) for (int i = 0; i < 9; i++) { float a = l + wide * (0.05f + 0.075f * (float)i); line(p, a, -1.5f + 0.16f * sinf((float)i), a + 0.05f, -0.95f + 0.16f * sinf((float)i), 0.12f, UI_RGBA(0x4c, 0xf4, 0xc4, 0x48)); }
    SHAPE(p, far, far, l, -0.1f, -side * 0.6f, -1.05f, -side * 0.1f, -0.1f);
    SHAPE(p, far, far, -side * 0.4f, -0.1f, side * 0.25f, -1.25f, side * 0.95f, -0.1f);
    SHAPE(p, near, near, side * 0.05f, -0.92f, side * 0.25f, -1.25f, side * 0.45f, -0.9f, side * 0.25f, -0.8f);
    box(p, l, -0.36f, wide, 0.34f, 0.06f, near, T(C(c4, e4, fc), C(5c, 74, b4)));
    disc(p, -side * 0.45f, -0.34f, 0.26f, near, near), box(p, -side * 0.45f - 0.08f, -0.3f, 0.16f, 0.2f, 0.07f, T(C(3c, 6c, a4), lit), T(C(3c, 6c, a4), lit));
    break;
  }
  case ART_SPAGONIA: {
    const uint32_t wall = T(C(f0, dc, b4), C(4c, 44, 84)), roof = T(C(d4, 64, 3c), C(34, 1c, 54));
    tower(p, side * 0.02f, -0.1f, 1, wall, roof, dark ? lit : WHITE);
    for (int i = 0; i < 4; i++) {
      float a = l + wide * (i < 2 ? 0.01f + 0.2f * (float)i : 0.2f + 0.205f * (float)i), e = wide * 0.19f, t = -0.62f - 0.14f * (float)(i % 2);
      box(p, a, t, e, -t - 0.04f, 0, wall, wall);
      SHAPE(p, roof, roof, a - 0.02f, t, a + e / 2, t - 0.24f, a + e + 0.02f, t);
      for (int j = 0; j < 2; j++) box(p, a + e * (0.18f + 0.4f * (float)j), t + 0.14f, e * 0.22f, 0.16f, 0.02f, dark ? lit : roof, dark ? lit : roof);
    }
    box(p, l, -0.16f, wide, 0.14f, 0.02f, T(C(b4, 9c, 84), C(24, 1c, 4c)), T(C(b4, 9c, 84), C(24, 1c, 4c)));
    break;
  }
  case ART_CHUN_NAN: {
    const uint32_t far = T(C(6c, b4, 8c), C(24, 3c, 64)), near = T(C(3c, 84, 5c), C(14, 24, 44));
    for (int i = 0; i < 3; i++) box(p, l + wide * (0.04f + 0.34f * (float)i), -1.05f + 0.3f * (float)(i % 2), wide * 0.2f, 1.02f - 0.3f * (float)(i % 2), 0.16f, far, far);
    pagoda(p, side * 0.02f, -0.22f, 0.7f, T(C(d4, 34, 2c), C(7c, 1c, 3c)), dark ? lit : C(ff, f0, d0));
    box(p, l, -0.28f, wide, 0.26f, 0.05f, near, near);
    break;
  }
  case ART_SHAMAR: {
    const uint32_t sand = T(C(ec, b4, 5c), C(5c, 44, 6c)), wall = T(C(ff, e8, b4), C(74, 5c, 84)), top = T(C(1c, 94, 7c), C(1c, 4c, 6c));
    dome(p, -side * 0.4f, -0.2f, 0.8f, wall, top), dome(p, side * 0.44f, -0.2f, 0.62f, wall, top), dome(p, side * 0.04f, -0.2f, 1.02f, wall, top);
    box(p, side * 0.04f - 0.1f, -0.52f, 0.2f, 0.36f, 0.09f, dark ? lit : C(8c, 54, 24), dark ? lit : C(8c, 54, 24)), box(p, l, -0.28f, wide, 0.26f, 0.05f, sand, sand);
    break;
  }
  case ART_ADABAT: {
    const uint32_t sea = T(C(1c, b4, c4), C(14, 34, 6c)), sand = T(C(fc, e4, a4), C(5c, 5c, 84)), trunk = T(C(8c, 54, 24), C(1c, 14, 34)), leaf = T(C(2c, 9c, 4c), C(1c, 44, 44));
    box(p, l, -0.62f, wide, 0.6f, 0.02f, sea, sea), box(p, -side * 0.86f, -0.3f, side * 1.72f, 0.28f, 0.14f, sand, sand);
    palm(p, -side * 0.42f, -0.2f, 1.1f, trunk, leaf), palm(p, side * 0.2f, -0.2f, 0.8f, trunk, leaf);
    break;
  }
  case ART_EGGMANLAND: {
    const uint32_t wall = T(C(7c, 5c, 6c), C(34, 1c, 34)), pipe = T(C(4c, 34, 44), C(1c, 0c, 1c)), fire = C(ff, 84, 24);
    for (int i = 0; i < 4; i++) { float a = l + wide * (0.06f + 0.24f * (float)i), t = -1.05f + 0.22f * (float)(i % 2); box(p, a, t, 0.18f, -t - 0.04f, 0.02f, pipe, pipe), disc(p, a + 0.09f, t - 0.1f, 0.1f, fire, UI_RGBA(0xff, 0x44, 0x14, 0xa0)); }
    box(p, l, -0.62f, wide, 0.6f, 0.02f, wall, wall), gear(p, 0, -0.62f, 0.42f, fire, pipe);
    for (int i = 0; i < 6; i++) box(p, l + wide * (0.05f + 0.16f * (float)i), -0.24f, wide * 0.09f, 0.08f, 0.01f, GOLD, GOLD);
    break;
  }
  }
#undef T
  ui_line_box(c, x, y, w, h, 10, 3, UI_RGBA(0x9c, 0xe4, 0xff, 0xff));
}

void map_art_when(UiCanvas *c, int when, float x, float y, float r) {
  Pen p = {c, x, y, r};
  if (when == ART_BOSS) {
    SHAPE(p, C(ff, 6c, 5c), C(cc, 14, 24), 0, -0.86f, 0.94f, 0.76f, -0.94f, 0.76f);
    line(p, 0, -0.3f, 0, 0.22f, 0.2f, WHITE), disc(p, 0, 0.5f, 0.12f, WHITE, WHITE);
  } else if (when == ART_NIGHT) {
    disc(p, 0, 0, 1, C(5c, 3c, c4), C(1c, 14, 5c));
    float at[28];
    for (int i = 0; i < 7; i++) {
      float a = -1.5f + (float)i * 0.5f;
      at[i * 2] = 0.12f - 0.68f * cosf(a), at[i * 2 + 1] = 0.68f * sinf(a);
      at[(13 - i) * 2] = 0.22f - 0.34f * cosf(a), at[(13 - i) * 2 + 1] = 0.6f * sinf(a);
    }
    shape(p, at, 14, 0.01f, WHITE, C(d4, dc, ff));
    disc(p, 0.4f, -0.28f, 0.09f, WHITE, WHITE), disc(p, 0.52f, 0.24f, 0.06f, WHITE, WHITE);
  } else {
    disc(p, 0, 0, 1, C(4c, bc, ff), C(14, 5c, dc));
    for (int i = 0; i < 8; i++) { float a = (float)i * 0.7853982f; line(p, cosf(a) * 0.56f, sinf(a) * 0.56f, cosf(a) * 0.74f, sinf(a) * 0.74f, 0.14f, C(ff, ec, 8c)); }
    disc(p, 0, 0, 0.4f, C(ff, f8, c4), C(ff, cc, 4c));
  }
}

void map_art_rank(UiCanvas *c, int rank, float x, float y, float high) {
  static const char *const letter[] = {"C", "B", "A", "S"};
  static const uint32_t color[] = {C(e8, a4, 9c), C(ff, b4, 6c), C(dc, ec, ff), C(ff, dc, 5c)}, edge[] = {C(6c, 24, 2c), C(8c, 3c, 0c), C(3c, 54, 8c), C(b4, 64, 04)};
  if (rank < 0 || rank > 3) return;
  UiTextStyle style = {.size = high, .bold = 1, .color = color[rank], .outline = edge[rank], .outline_width = high * 0.07f, .align = UI_ALIGN_CENTER};
  ui_text(c, x, y, letter[rank], &style);
}

void map_art_extra(UiCanvas *c, int which, float x, float y, float r) {
  Pen p = {c, x, y, r};
  const uint32_t pale = C(d4, f0, ff), blue = C(1c, 5c, dc), deep = C(0c, 24, 74);
  switch (which) {
  case 0:  // A picture in its frame.
    box(p, -1, -0.78f, 2, 1.56f, 0.12f, WHITE, C(b4, dc, ff)), box(p, -0.86f, -0.64f, 1.72f, 1.28f, 0.06f, C(2c, 8c, f4), C(9c, e4, ff)), disc(p, 0.44f, -0.3f, 0.19f, C(ff, ec, 8c), GOLD);
    SHAPE(p, C(2c, 9c, 5c), C(14, 64, 4c), -0.82f, 0.6f, -0.26f, -0.26f, 0.3f, 0.6f);
    SHAPE(p, C(5c, cc, 6c), C(1c, 84, 4c), -0.1f, 0.6f, 0.36f, 0.06f, 0.82f, 0.6f);
    break;
  case 1:  // Two notes.
    SHAPE(p, WHITE, WHITE, -0.42f, -0.72f, 0.7f, -0.96f, 0.7f, -0.62f, -0.42f, -0.38f);
    line(p, -0.35f, -0.62f, -0.35f, 0.6f, 0.15f, pale), line(p, 0.63f, -0.84f, 0.63f, 0.38f, 0.15f, pale);
    box(p, -0.84f, 0.42f, 0.57f, 0.42f, 0.2f, WHITE, C(9c, d4, ff)), box(p, 0.14f, 0.2f, 0.57f, 0.42f, 0.2f, WHITE, C(9c, d4, ff));
    break;
  case 2:  // A film.
    box(p, -1, -0.74f, 2, 1.48f, 0.1f, deep, deep), ui_line_box(c, x - r, y - 0.74f * r, 2 * r, 1.48f * r, 0.1f * r, 0.06f * r, pale);
    for (int i = 0; i < 6; i++) for (int j = 0; j < 2; j++) box(p, -0.86f + 0.31f * (float)i, j ? 0.5f : -0.64f, 0.17f, 0.14f, 0.03f, WHITE, WHITE);
    box(p, -0.86f, -0.42f, 1.72f, 0.84f, 0.05f, C(4c, b4, ff), blue);
    SHAPE(p, WHITE, WHITE, -0.2f, -0.28f, 0.32f, 0, -0.2f, 0.28f);
    break;
  default:  // Papers, with a seal.
    box(p, -0.5f, -0.96f, 1.24f, 1.6f, 0.06f, C(8c, b4, ec), C(5c, 8c, d4)), box(p, -0.74f, -0.74f, 1.24f, 1.66f, 0.06f, WHITE, C(cc, e4, ff));
    for (int i = 0; i < 4; i++) line(p, -0.52f, -0.44f + 0.26f * (float)i, i == 3 ? 0 : 0.28f, -0.44f + 0.26f * (float)i, 0.08f, C(4c, 84, dc));
    disc(p, 0.36f, 0.6f, 0.28f, C(ff, 6c, 5c), C(c4, 14, 2c)), disc(p, 0.36f, 0.6f, 0.13f, WHITE, WHITE);
  }
}
