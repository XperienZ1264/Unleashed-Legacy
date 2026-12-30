// Draws the release's own pictures and sound, from nothing but the shapes and sums below:
//
//   make_art <folder>
//
// muestras-opciones.bin     what each video option does, shown on a small ray-traced street
// iconos-partidas.bin       ten icons for a game's data
// boost-moderno-sonido.wav  the modern boost's sound: a deep hit and a rush of air
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct { float x, y, z; } V;
static V v(float x, float y, float z) { return (V){x, y, z}; }
static V add(V a, V b) { return v(a.x + b.x, a.y + b.y, a.z + b.z); }
static V sub(V a, V b) { return v(a.x - b.x, a.y - b.y, a.z - b.z); }
static V mul(V a, float t) { return v(a.x * t, a.y * t, a.z * t); }
static V by(V a, V b) { return v(a.x * b.x, a.y * b.y, a.z * b.z); }
static float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static V unit(V a) { return mul(a, 1 / sqrtf(dot(a, a))); }
static V mix(V a, V b, float t) { return add(mul(a, 1 - t), mul(b, t)); }
static float clamp(float a, float lo, float hi) { return a < lo ? lo : a > hi ? hi : a; }
static float smooth(float a, float b, float x) { x = clamp((x - a) / (b - a), 0, 1); return x * x * (3 - 2 * x); }
static float chance(int x, int y, int k) {
  uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)k * 2246822519u;
  h = (h ^ h >> 13) * 1274126177u;
  return (float)((h ^ h >> 16) & 0xffffff) / 16777216.0f;
}
static float noise(float x, float y, int k) {
  int i = (int)floorf(x), j = (int)floorf(y);
  float u = smooth(0, 1, x - i), w = smooth(0, 1, y - j);
  return (chance(i, j, k) * (1 - u) + chance(i + 1, j, k) * u) * (1 - w) + (chance(i, j + 1, k) * (1 - u) + chance(i + 1, j + 1, k) * u) * w;
}

// --- The street.
typedef struct { V at, right, up, ahead; float zoom; } Camera;
typedef struct {
  float stretch;       // How many texels a pixel is long on the ground, over how many samples it gets: the texture filter.
  float shadow_texel;  // The shadow map's texel, in metres; 0 for exact shadows.
  int light;           // 0: full light. 1: the light map read in straight lines. 2: in curves.
  int bare;            // Only the light is seen.
} Look;
static const V SUN = {-0.5071f, 0.7071f, -0.4929f};

static Camera look_from(V at, V to, float zoom) {
  Camera c = {at};
  c.ahead = unit(sub(to, at));
  c.right = unit(v(-c.ahead.z, 0, c.ahead.x));
  V r = c.right, a = c.ahead;
  c.up = v(r.y * a.z - r.z * a.y, r.z * a.x - r.x * a.z, r.x * a.y - r.y * a.x);
  if (c.up.y < 0) c.up = mul(c.up, -1);
  c.zoom = zoom;
  return c;
}

// The street runs along z, its houses at x = -4 and x = 4; the lamp and the ball stand on it.
enum { NOTHING, GROUND, WALL, IRON, GLASS, BALL, RING, LEAF, ROOF };
typedef struct { float t; V n; int what; V p; } Hit;
static float house_top(float z, int side) { return 3.2f + 1.9f * chance((int)floorf(z / 7), side, 5); }

static void ball(V o, V d, V c, float r, int what, Hit *h) {
  V m = sub(o, c);
  float b = dot(m, d), q = b * b - dot(m, m) + r * r;
  if (q < 0) return;
  float t = -b - sqrtf(q);
  if (t > 1e-3f && t < h->t) h->t = t, h->what = what, h->n = mul(add(m, mul(d, t)), 1 / r);
}
static void box(V o, V d, V lo, V hi, int what, Hit *h) {
  float in = -1e9f, out = 1e9f, *op = &o.x, *dp = &d.x, *l = &lo.x, *u = &hi.x;
  int axis = 0;
  for (int i = 0; i < 3; i++) {
    float inv = 1 / (fabsf(dp[i]) < 1e-9f ? 1e-9f : dp[i]), a = (l[i] - op[i]) * inv, b = (u[i] - op[i]) * inv;
    if (a > b) { float s = a; a = b, b = s; }
    if (a > in) in = a, axis = i;
    if (b < out) out = b;
  }
  if (in > out || in < 1e-3f || in >= h->t) return;
  h->t = in, h->what = what, h->n = v(0, 0, 0);
  (&h->n.x)[axis] = dp[axis] > 0 ? -1 : 1;
}
static void ring(V o, V d, V c, float big, float thin, Hit *h) {
  V m = sub(o, c);
  if (dot(m, m) - powf(dot(m, d), 2) > (big + thin) * (big + thin)) return;
  float t = fmaxf(1e-3f, -dot(m, d) - big - thin);
  for (int i = 0; i < 60 && t < h->t; i++) {
    V p = add(m, mul(d, t));
    float q = sqrtf(p.x * p.x + p.y * p.y) - big, s = sqrtf(q * q + p.z * p.z) - thin;
    if (s < 1e-3f) {
      float k = q / sqrtf(p.x * p.x + p.y * p.y);
      h->t = t, h->what = RING, h->n = unit(v(p.x * k, p.y * k, p.z));
      return;
    }
    if (s > 3) return;
    t += s;
  }
}
static V hero = {0.35f, 0.55f, 7};
static int leaf_at(float a, float b) {  // Leaves scattered on a plane: one in each cell, a pointed oval turned its own way.
  for (int k = 0; k < 2; k++) {
    float x = a * 7 + k * 0.5f, y = b * 7 + k * 0.37f;
    for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
      int cx = (int)floorf(x) + i, cy = (int)floorf(y) + j;
      float ox = x - cx - chance(cx, cy, k), oy = y - cy - chance(cx, cy, k + 9), turn = 6.28f * chance(cx, cy, k + 4);
      float u = ox * cosf(turn) + oy * sinf(turn), w = oy * cosf(turn) - ox * sinf(turn);
      if (fabsf(u) < 0.62f && fabsf(w) < 0.27f * (1 - u * u / 0.3844f)) return 1 + (int)(3.99f * chance(cx, cy, k + 7));
    }
  }
  return 0;
}
static void trace(V o, V d, Hit *h) {
  h->t = 200, h->what = NOTHING;
  if (d.y < 0) { float t = -o.y / d.y; if (t > 1e-3f && t < h->t) h->t = t, h->what = GROUND, h->n = v(0, 1, 0); }
  for (int side = 0; side < 2; side++) {
    if (fabsf(d.x) < 1e-6f) continue;
    float wall = side ? 4 : -4, t = (wall - o.x) / d.x;
    if (t > 1e-3f && t < h->t) {
      float y = o.y + d.y * t, z = o.z + d.z * t;
      if (y > 0 && z < 58 && y < house_top(z, side)) h->t = t, h->what = WALL, h->n = v(side ? -1 : 1, 0, 0);
    }
  }
  if (fabsf(d.z) > 1e-6f) {  // The gate at the end, with its arch.
    float t = (58 - o.z) / d.z;
    V p = add(o, mul(d, t));
    if (t > 1e-3f && t < h->t && fabsf(p.x) < 4.2f && p.y > 0 && p.y < 6 && !(fabsf(p.x) < 2 && p.y < 2.4f + sqrtf(fmaxf(0, 4 - p.x * p.x)))) h->t = t, h->what = WALL, h->n = v(0, 0, -1);
  }
  static const V lamp = {-2.55f, 0, 9};
  box(o, d, add(lamp, v(-0.06f, 0, -0.06f)), add(lamp, v(0.06f, 3.3f, 0.06f)), IRON, h);
  box(o, d, add(lamp, v(-0.06f, 3.02f, -0.045f)), add(lamp, v(0.95f, 3.11f, 0.045f)), IRON, h);
  box(o, d, add(lamp, v(0.66f, 2.35f, -0.17f)), add(lamp, v(1.0f, 2.8f, 0.17f)), GLASS, h);
  for (int i = 0; i < 4; i++) box(o, d, add(lamp, v(0.58f + 0.06f * i, 2.8f + 0.055f * i, -0.25f + 0.06f * i)), add(lamp, v(1.08f - 0.06f * i, 2.86f + 0.055f * i, 0.25f - 0.06f * i)), IRON, h);
  ball(o, d, add(lamp, v(0, 3.4f, 0)), 0.12f, IRON, h);
  ball(o, d, hero, 0.55f, BALL, h);
  for (int i = 0; i < 6; i++) ring(o, d, v(0.35f + 0.9f * sinf(i * 0.9f), 1.0f, 13 + i * 3.2f), 0.36f, 0.075f, h);
  if (fabsf(d.z) > 1e-6f) {  // The tree over the houses on the left.
    for (int k = 0; k < 3; k++) {
      float t = (12.5f + k * 0.6f - o.z) / d.z;
      V p = add(o, mul(d, t));
      if (t < 1e-3f || t >= h->t) continue;
      float away = powf((p.x + 3.6f) / 2.4f, 2) + powf((p.y - 4.4f) / 1.5f, 2);
      if (away < 1 && leaf_at(p.x + k * 3.1f, p.y + k * 1.7f)) h->t = t, h->what = LEAF, h->n = v(0, 0, -1);
    }
  }
  h->p = add(o, mul(d, h->t));
}
static int shaded(V p) {
  Hit h;
  trace(add(p, mul(SUN, 0.02f)), SUN, &h);
  return h.what != NOTHING;
}
// How much sun reaches a place on the ground, from a shadow map with texels of this size.
static float sun_on_ground(V p, float texel) {
  if (texel <= 0) return shaded(p) ? 0 : 1;
  float x = p.x / texel - 0.5f, z = p.z / texel - 0.5f, i = floorf(x), j = floorf(z), u = x - i, w = z - j, s[4];
  for (int k = 0; k < 4; k++) s[k] = shaded(v((i + (k & 1) + 0.5f) * texel, 0, (j + (k >> 1) + 0.5f) * texel)) ? 0 : 1;
  return (s[0] * (1 - u) + s[1] * u) * (1 - w) + (s[2] * (1 - u) + s[3] * u) * w;
}
static V stones(float x, float z) {
  x *= 1.35f, z *= 1.35f;
  float near = 9, next = 9;
  int who = 0;
  for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
    int cx = (int)floorf(x) + i, cz = (int)floorf(z) + j;
    float ox = cx + 0.15f + 0.7f * chance(cx, cz, 1) - x, oz = cz + 0.15f + 0.7f * chance(cx, cz, 2) - z, r = sqrtf(ox * ox + oz * oz);
    if (r < near) next = near, near = r, who = cx * 31 + cz; else if (r < next) next = r;
  }
  V stone = mix(v(0.60f, 0.47f, 0.38f), v(0.76f, 0.62f, 0.49f), chance(who, 3, 3));
  stone = mul(stone, 0.86f + 0.28f * noise(x * 9, z * 9, 4));
  return mix(v(0.80f, 0.78f, 0.74f), stone, smooth(0.05f, 0.11f, next - near));
}
static V wall_colour(V p, V n) {
  float along = n.x ? p.z : p.x, cell = floorf(along / 3.5f), at = along - cell * 3.5f;
  V white = mul(v(0.93f, 0.94f, 0.98f), 0.95f + 0.05f * noise(along * 6, p.y * 6, 8)), blue = v(0.10f, 0.27f, 0.67f), dark = v(0.05f, 0.14f, 0.38f);
  if (n.z) return white;
  int side = n.x < 0;
  if (((int)cell + side) & 1) {  // A door.
    if (at > 1.1f && at < 2.3f && p.y < 2.3f) return at < 1.2f || at > 2.2f || p.y > 2.2f ? mul(blue, 1.3f) : fabsf(at - 1.7f) < 0.03f || fabsf(p.y - 1.1f) < 0.04f ? dark : blue;
  } else if (at > 0.7f && at < 2.8f && p.y > 1.1f && p.y < 2.3f) {  // A window with its shutters.
    if (at < 1.2f || at > 2.3f) return fmodf(p.y * 11, 1) < 0.25f ? dark : blue;
    return fabsf(at - 1.75f) < 0.05f || fabsf(p.y - 1.7f) < 0.04f || p.y < 1.18f || p.y > 2.22f || at < 1.27f || at > 2.23f ? v(0.95f, 0.96f, 1) : v(0.25f, 0.38f, 0.55f);
  }
  float top = house_top(p.z, side);
  return p.y < 0.35f || p.y > top - 0.16f ? mul(v(0.45f, 0.60f, 0.86f), 1) : white;
}
static V sky(V d) {
  V c = mix(v(0.62f, 0.80f, 0.97f), v(0.10f, 0.33f, 0.78f), smooth(-0.02f, 0.5f, d.y));
  if (d.y > 0.02f) {
    float x = d.x / (d.y + 0.15f), z = d.z / (d.y + 0.15f), n = 0.55f * noise(x * 1.6f, z * 1.1f, 11) + 0.3f * noise(x * 3.7f, z * 2.9f, 12) + 0.15f * noise(x * 8, z * 7, 13);
    c = mix(c, v(1, 1, 1), 0.85f * smooth(0.55f, 0.8f, n) * smooth(0.02f, 0.12f, d.y));
  }
  return c;
}
// The light kept in a coarse map, as a stage's is, on the ground and on the walls.
static float kept_light(V p, V n, int curves) {
  float a = n.y ? p.x : p.y, b = p.z, cell = 0.9f, x = a / cell - 0.5f, y = b / cell - 0.5f, i = floorf(x), j = floorf(y), u = x - i, w = y - j, sum = 0;
  float ku[4] = {0, 1 - u, u, 0}, kw[4] = {0, 1 - w, w, 0};
  if (curves) for (int k = 0; k < 2; k++) {
    float t = k ? w : u, *o = k ? kw : ku;
    o[0] = (1 - t) * (1 - t) * (1 - t) / 6, o[1] = (4 - 6 * t * t + 3 * t * t * t) / 6, o[3] = t * t * t / 6, o[2] = 1 - o[0] - o[1] - o[3];
  }
  for (int r = 0; r < 4; r++) for (int c = 0; c < 4; c++) {
    float weight = ku[c] * kw[r];
    if (!weight) continue;
    float s = (i + c - 1 + 0.5f) * cell, t = (j + r - 1 + 0.5f) * cell;
    V q = n.y ? v(s, 0, t) : v(p.x, s, t);
    float open = n.y ? 0.35f + 0.65f * smooth(0, 4, 4 - fabsf(s)) : 0.45f + 0.3f * clamp(s / 4, 0, 1);
    sum += weight * (open * 0.42f + (dot(n, SUN) > 0 && !shaded(add(q, mul(n, 0.02f))) ? 0.62f : 0));
  }
  return sum;
}
static V colour(V o, V d, const Look *look, float pixel) {
  Hit h;
  trace(o, d, &h);
  if (h.what == NOTHING) return look->bare ? v(1, 1, 1) : sky(d);
  float sun = dot(h.n, SUN) > 0 ? dot(h.n, SUN) : 0;
  V base = v(1, 1, 1), shine = v(0, 0, 0);
  switch (h.what) {
  case GROUND: {
    float wide = pixel * h.t, tall = wide / fmaxf(0.02f, -d.y);
    int n = look->stretch > 0 ? 12 : 1;
    float reach = look->stretch > 0 ? fmaxf(wide, tall / look->stretch) : 0;
    base = v(0, 0, 0);
    for (int k = 0; k < n; k++) base = add(base, mul(stones(h.p.x + (chance(k, 1, 21) - 0.5f) * reach, h.p.z + (chance(k, 2, 21) - 0.5f) * reach), 1.0f / n));
    sun *= look->light ? 1 : sun_on_ground(h.p, look->shadow_texel) * 1.25f;
    break;
  }
  case WALL: base = wall_colour(h.p, h.n); sun *= look->light ? 1 : shaded(add(h.p, mul(h.n, 0.02f))) ? 0 : 1.1f; break;
  case IRON: base = v(0.12f, 0.16f, 0.17f); shine = mul(v(1, 1, 1), 0.3f * powf(fmaxf(0, dot(h.n, unit(sub(SUN, d)))), 20)); break;
  case GLASS: base = v(1.0f, 0.95f, 0.82f), sun = 0.6f; break;
  case LEAF: base = mix(v(0.10f, 0.34f, 0.07f), v(0.42f, 0.63f, 0.16f), noise(h.p.x * 4, h.p.y * 4, 30)); sun = 0.55f; break;
  case BALL: {  // Blue, with a white band and a red star's worth of stripe.
    float band = h.n.y * 0.8f + h.n.x * 0.35f;
    base = fabsf(band) < 0.13f ? v(0.96f, 0.96f, 0.98f) : fabsf(band) < 0.24f ? v(0.86f, 0.12f, 0.13f) : v(0.08f, 0.25f, 0.85f);
    shine = mul(v(1, 1, 1), 0.7f * powf(fmaxf(0, dot(h.n, unit(sub(SUN, d)))), 40)), sun *= 1.1f;
    break;
  }
  case RING: base = v(1.0f, 0.72f, 0.10f); shine = mul(v(1, 0.95f, 0.7f), 0.8f * powf(fmaxf(0, dot(h.n, unit(sub(SUN, d)))), 24)); break;
  }
  if (look->light) {
    float light = h.what == GROUND || h.what == WALL ? kept_light(h.p, h.n, look->light == 2) : 0.4f + 0.6f * sun;
    V tint = mix(v(0.42f, 0.52f, 0.80f), v(1.0f, 0.97f, 0.90f), smooth(0.1f, 0.75f, light));
    return mul(by(look->bare && (h.what == GROUND || h.what == WALL) ? v(1, 1, 1) : base, tint), clamp(0.35f + light, 0, 1.15f));
  }
  V light = add(mul(v(0.40f, 0.47f, 0.66f), 0.85f + 0.15f * h.n.y), mul(v(1.0f, 0.93f, 0.80f), sun));
  V c = add(by(base, light), shine);
  return mix(c, v(0.66f, 0.80f, 0.95f), 0.55f * smooth(25, 90, h.t));
}

// --- Pictures.
typedef struct { int w, h; V *p; } Picture;
static Picture picture(int w, int h) { return (Picture){w, h, calloc((size_t)w * h, sizeof(V))}; }
static V *at(const Picture *p, int x, int y) { return &p->p[(x < 0 ? 0 : x >= p->w ? p->w - 1 : x) + (size_t)(y < 0 ? 0 : y >= p->h ? p->h - 1 : y) * p->w]; }
static V read_at(const Picture *p, float x, float y) {
  int i = (int)floorf(x), j = (int)floorf(y);
  float u = x - i, w = y - j;
  return mix(mix(*at(p, i, j), *at(p, i + 1, j), u), mix(*at(p, i, j + 1), *at(p, i + 1, j + 1), u), w);
}
static Picture render(const Camera *c, int w, int h, int samples, const Look *look) {
  Picture out = picture(w, h);
#pragma omp parallel for schedule(dynamic, 4)
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    V sum = v(0, 0, 0);
    for (int s = 0; s < samples; s++) {
      float ox = samples == 1 ? 0.5f : (s + 0.5f) / samples, oy = 0.5f;
      if (samples > 1) { oy = 0; float f = 0.5f; for (int b = s; b; b >>= 1, f /= 2) oy += (b & 1) * f; oy += 0.5f / samples; }
      float px = (x + ox - w / 2.0f) / h * 2 / c->zoom, py = (h / 2.0f - y - oy) / h * 2 / c->zoom;
      V k = colour(c->at, unit(add(c->ahead, add(mul(c->right, px), mul(c->up, py)))), look, 2 / c->zoom / h);
      sum = add(sum, v(clamp(k.x, 0, 1), clamp(k.y, 0, 1), clamp(k.z, 0, 1)));
    }
    out.p[(size_t)y * w + x] = mul(sum, 1.0f / samples);
  }
  return out;
}
static Picture resized(const Picture *from, int w, int h) {
  Picture out = picture(w, h);
  int n = from->w > w ? (from->w + w - 1) / w + 1 : 1;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    V sum = v(0, 0, 0);
    for (int j = 0; j < n; j++) for (int i = 0; i < n; i++) sum = add(sum, read_at(from, (x + (i + 0.5f) / n) * from->w / w - 0.5f, (y + (j + 0.5f) / n) * from->h / h - 0.5f));
    out.p[(size_t)y * w + x] = mul(sum, 1.0f / (n * n));
  }
  return out;
}
static float grey(V c) { return c.x * 0.3f + c.y * 0.59f + c.z * 0.11f; }
static Picture softened(const Picture *from) {  // Only the edges, along them.
  Picture out = picture(from->w, from->h);
  for (int y = 0; y < from->h; y++) for (int x = 0; x < from->w; x++) {
    float n = grey(*at(from, x, y - 1)), s = grey(*at(from, x, y + 1)), w = grey(*at(from, x - 1, y)), e = grey(*at(from, x + 1, y));
    float gx = e - w, gy = s - n, size = sqrtf(gx * gx + gy * gy);
    V sum = *at(from, x, y);
    if (size > 0.06f) {
      float dx = -gy / size, dy = gx / size;
      for (int k = 1; k <= 3; k++) sum = add(sum, add(read_at(from, x + dx * k, y + dy * k), read_at(from, x - dx * k, y - dy * k)));
      sum = mix(mul(sum, 1.0f / 7), read_at(from, x + gx / size * 0.35f, y + gy / size * 0.35f), 0.3f);
    }
    out.p[(size_t)y * from->w + x] = sum;
  }
  return out;
}
static Picture rushing(const Picture *from, int samples, float strength) {  // Blurred away from the middle, as in a boost.
  Picture out = picture(from->w, from->h);
  float cx = from->w * 0.5f, cy = from->h * 0.52f;
  for (int y = 0; y < from->h; y++) for (int x = 0; x < from->w; x++) {
    float dx = (x - cx) / from->h, dy = (y - cy) / from->h, r = sqrtf(dx * dx + dy * dy), much = strength * smooth(0.16f, 0.7f, r);
    V sum = v(0, 0, 0);
    for (int k = 0; k < samples; k++) { float t = 1 - much * k / samples; sum = add(sum, read_at(from, cx + (x - cx) * t, cy + (y - cy) * t)); }
    out.p[(size_t)y * from->w + x] = mul(sum, 1.0f / samples);
  }
  return out;
}
static FILE *book;
static uint32_t pages;
static void keep(const char *name, const Picture *p) {
  char field[16] = {0};
  snprintf(field, sizeof field, "%s", name);
  uint32_t size[2] = {(uint32_t)p->w, (uint32_t)p->h};
  fwrite(field, 1, 16, book), fwrite(size, 4, 2, book);
  for (size_t i = 0; i < (size_t)p->w * p->h; i++) {
    uint8_t rgb[3] = {(uint8_t)(clamp(p->p[i].x, 0, 1) * 255 + 0.5f), (uint8_t)(clamp(p->p[i].y, 0, 1) * 255 + 0.5f), (uint8_t)(clamp(p->p[i].z, 0, 1) * 255 + 0.5f)};
    fwrite(rgb, 1, 3, book);
  }
  pages++;
}
static void keep_step(const char *name, int step, const Picture *p) {
  char full[16];
  snprintf(full, sizeof full, "%s%d", name, step);
  keep(full, p);
}

// "60 FPS" in strokes, on a dark plate.
static float stroke(float x, float y, float ax, float ay, float bx, float by_) {
  float dx = bx - ax, dy = by_ - ay, t = clamp(((x - ax) * dx + (y - ay) * dy) / (dx * dx + dy * dy + 1e-6f), 0, 1);
  return hypotf(x - ax - dx * t, y - ay - dy * t);
}
static void plate(Picture *p, float left, float top, float wide, float high) {
  static const float lines[][5] = {  // The letter, then a stroke in a box of 1 by 1.6.
    {0, 0.9f, 0, 0.1f, 0.5f}, {0, 0.1f, 0.5f, 0, 1.1f}, {0, 0, 1.1f, 0, 1.4f}, {0, 0, 1.4f, 0.2f, 1.6f}, {0, 0.2f, 1.6f, 0.8f, 1.6f}, {0, 0.8f, 1.6f, 1, 1.4f}, {0, 1, 1.4f, 1, 1.0f}, {0, 1, 1.0f, 0.8f, 0.8f}, {0, 0.8f, 0.8f, 0.08f, 0.8f},
    {1, 0.2f, 0, 0.8f, 0}, {1, 0.8f, 0, 1, 0.2f}, {1, 1, 0.2f, 1, 1.4f}, {1, 1, 1.4f, 0.8f, 1.6f}, {1, 0.8f, 1.6f, 0.2f, 1.6f}, {1, 0.2f, 1.6f, 0, 1.4f}, {1, 0, 1.4f, 0, 0.2f}, {1, 0, 0.2f, 0.2f, 0},
    {3, 0, 0, 0, 1.6f}, {3, 0, 0, 0.9f, 0}, {3, 0, 0.8f, 0.75f, 0.8f},
    {4, 0, 0, 0, 1.6f}, {4, 0, 0, 0.8f, 0}, {4, 0.8f, 0, 1, 0.2f}, {4, 1, 0.2f, 1, 0.65f}, {4, 1, 0.65f, 0.8f, 0.85f}, {4, 0.8f, 0.85f, 0, 0.85f},
    {5, 1, 0.1f, 0.8f, 0}, {5, 0.8f, 0, 0.2f, 0}, {5, 0.2f, 0, 0, 0.2f}, {5, 0, 0.2f, 0, 0.6f}, {5, 0, 0.6f, 0.2f, 0.8f}, {5, 0.2f, 0.8f, 0.8f, 0.8f}, {5, 0.8f, 0.8f, 1, 1.0f}, {5, 1, 1.0f, 1, 1.4f}, {5, 1, 1.4f, 0.8f, 1.6f}, {5, 0.8f, 1.6f, 0.2f, 1.6f}, {5, 0.2f, 1.6f, 0, 1.5f}};
  float unit_ = high * 0.45f / 1.6f, start = left + (wide - unit_ * (5 * 1.42f + 1)) / 2, base = top + high * 0.275f;
  for (int y = 0; y < p->h; y++) for (int x = 0; x < p->w; x++) {
    float px = x + 0.5f, py = y + 0.5f, r = high * 0.22f, qx = fmaxf(fabsf(px - left - wide / 2) - wide / 2 + r, 0), qy = fmaxf(fabsf(py - top - high / 2) - high / 2 + r, 0);
    float in = clamp(0.5f + r - hypotf(qx, qy), 0, 1), ink = 0;
    if (in <= 0) continue;
    for (unsigned i = 0; i < sizeof lines / sizeof *lines; i++) {
      float d = stroke((px - start) / unit_ - lines[i][0] * 1.42f, (py - base) / unit_, lines[i][1], lines[i][2], lines[i][3], lines[i][4]);
      ink = fmaxf(ink, clamp(0.5f + (0.13f - d) * unit_, 0, 1));
    }
    V *q = at(p, x, y);
    *q = mix(mix(*q, v(0.05f, 0.11f, 0.17f), 0.92f * in), v(0.95f, 0.98f, 1), ink);
  }
}
static Picture emerald(int w, int h) {  // A cut stone close by, for the cutscenes' quality.
  Picture out = picture(w, h);
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    V sum = v(0, 0, 0);
    for (int s = 0; s < 16; s++) {
      float px = (x + (s % 4 + 0.5f) / 4 - w / 2.0f) / h * 2, py = (y + (s / 4 + 0.5f) / 4 - h / 2.0f) / h * 2, r = hypotf(px, py), turn = atan2f(py, px);
      float facet = floorf(turn / 0.7854f + 0.5f) * 0.7854f, across = r * cosf(turn - facet), table = across / 0.82f;
      V c = mix(v(0.06f, 0.03f, 0.12f), v(0.20f, 0.08f, 0.22f), noise(px * 3 + 5, py * 3 + 5, 40));
      if (table < 1) {
        float light = table < 0.55f ? 0.62f + 0.3f * smooth(0.7f, -0.7f, px + py) : 0.35f + 0.6f * (0.5f + 0.5f * cosf(facet + 2.2f));
        c = mul(v(0.10f, 0.95f, 0.45f), light);
        float edge = fminf(fabsf(table - 0.55f), fabsf(sinf((turn - facet) - 0.3927f)) * r * (table > 0.55f ? 1 : 9));
        c = mix(v(0.75f, 1, 0.85f), c, smooth(0.0f, 0.03f, edge));
        c = mix(c, v(1, 1, 1), smooth(0.13f, 0.02f, hypotf(px + 0.3f, py + 0.32f)));
      }
      sum = add(sum, c);
    }
    out.p[(size_t)y * w + x] = mul(sum, 1 / 16.0f);
  }
  return out;
}

static void options(const char *path) {
  book = fopen(path, "wb+");
  fwrite("OPTPICS1", 1, 8, book), fwrite(&pages, 4, 1, book);
  Look plain = {8, 0, 0, 0};
  Camera lamp = look_from(v(-1.75f, 1.6f, 4.2f), v(-2.05f, 2.95f, 9), 5.6f);
  static const int counts[] = {1, 2, 4, 8};
  for (int i = 0; i < 4; i++) { Picture p = render(&lamp, 196, 84, counts[i], &plain); keep_step("msaa", i, &p); }
  Camera tree = look_from(v(-1.6f, 1.6f, 6), v(-3.2f, 4.3f, 12.5f), 6.2f);
  for (int i = 0; i < 2; i++) { Picture p = render(&tree, 196, 84, i ? 8 : 1, &plain); keep_step("alfa", i, &p); }
  { Picture p = render(&lamp, 196, 84, 1, &plain), q = softened(&p); keep_step("fxaa", 0, &p), keep_step("fxaa", 1, &q); }
  Camera floor_ = look_from(v(-0.4f, 0.85f, 2.2f), v(-1.6f, 0.05f, 9), 2.4f);
  for (int i = 0; i < 5; i++) { Look l = plain; l.stretch = (float)(1 << i); Picture p = render(&floor_, 392, 168, 8, &l); keep_step("texturas", i, &p); }
  Camera feet = look_from(v(0.55f, 1.55f, 4.4f), v(0.75f, 0.12f, 7.45f), 3.3f);
  for (int i = 0; i < 6; i++) { Look l = plain; l.shadow_texel = 0.26f / (float)(1 << i); Picture p = render(&feet, 280, 120, 8, &l); keep_step("sombras", i, &p); }
  Camera street = look_from(v(0.2f, 1.55f, 1.6f), v(0.1f, 1.35f, 12), 1.55f);
  for (int i = 0; i < 2; i++) { Look l = plain; l.light = 1 + i, l.bare = 1; Picture p = render(&street, 784, 336, 6, &l); keep_step("gi", i, &p); }
  for (int s = 50; s <= 200; s += 25) { Picture p = render(&lamp, 196 * s / 100, 84 * s / 100, 1, &plain), q = resized(&p, 196, 84); keep_step("escala", s, &q); }
  Picture scene = render(&street, 784, 336, 12, &plain), wide = render(&street, 596, 336, 12, &plain);
  for (int i = 0; i < 4; i++) {
    Picture p = picture(596, 336);
    memcpy(p.p, wide.p, 596 * 336 * sizeof(V));
    if (i == 2) for (int y = 0; y < 336; y++) for (int x = 0; x < 596; x++) if (x < 74 || x >= 522) p.p[y * 596 + x] = v(0, 0, 0);
    keep_step("forma", i, &p);
  }
  keep("escena", &scene);
  Camera near = look_from(v(0.1f, 1.0f, 5.1f), v(0.35f, 0.6f, 7), 2.6f);
  { Picture p = render(&near, 392, 168, 12, &plain); keep("detalle", &p); }
  Camera corner = look_from(v(-0.6f, 1.7f, 8), v(4, 2.0f, 10.4f), 2.6f);
  { Picture p = render(&corner, 392, 168, 12, &plain); keep_step("contador", 0, &p); plate(&p, 232, 18, 142, 46); keep_step("contador", 1, &p); }
  { Picture a = resized(&scene, 261, 112), b = resized(&a, 784, 336), p = rushing(&b, 5, 0.22f), q = rushing(&scene, 48, 0.34f); keep_step("turbo", 0, &p), keep_step("turbo", 1, &q); }
  Camera later = look_from(v(-0.75f, 1.55f, 3.2f), v(-1.5f, 1.35f, 12), 1.55f);
  { Picture p = render(&later, 784, 336, 12, &plain), q = picture(784, 336);
    for (int y = 0; y < 336; y++) memcpy(q.p + y * 784, (y < 150 ? scene.p : p.p) + y * 784, 784 * sizeof(V));
    keep_step("vsync", 0, &q), keep_step("vsync", 1, &p); }
  { Picture p = emerald(392, 168), s = resized(&p, 98, 42), q = resized(&s, 392, 168); keep_step("cine", 0, &q), keep_step("cine", 1, &p); }
  for (int i = 0; i < 10; i++) {
    hero = v(0.35f, 0.55f + 0.35f * fabsf(sinf(i * 0.7f)), 7 + i * 0.75f);
    Camera c = look_from(v(0.2f, 1.45f, 1.9f + i * 0.75f), v(0.1f, 1.2f, 12 + i * 0.75f), 1.55f);
    Picture p = render(&c, 410, 336, 8, &plain), q = rushing(&p, 24, 0.2f);
    keep_step("cuadro", i, &q);
  }
  fseek(book, 8, SEEK_SET), fwrite(&pages, 4, 1, book), fclose(book);
  printf("%u option pictures\n", pages);
}

// --- Icons for a game's data: one sign each, in light, on a round plate of its own colour.
static float polygon(const float (*p)[2], int n, float x, float y) {  // Distance, less than 0 inside.
  float d = 1e9f, s = 1;
  for (int i = 0, j = n - 1; i < n; j = i++) {
    d = fminf(d, stroke(x, y, p[i][0], p[i][1], p[j][0], p[j][1]));
    if ((p[i][1] > y) != (p[j][1] > y) && x < (p[j][0] - p[i][0]) * (y - p[i][1]) / (p[j][1] - p[i][1]) + p[i][0]) s = -s;
  }
  return s * d;
}
static float spiky(float x, float y, int points, float out, float in) {
  float p[32][2];
  for (int i = 0; i < points * 2; i++) { float a = 3.14159f * i / points - 1.5708f, r = i & 1 ? in : out; p[i][0] = cosf(a) * r, p[i][1] = sinf(a) * r; }
  return polygon(p, points * 2, x, y);
}
static float sign_of(int which, float x, float y) {
  float r = hypotf(x, y), a = atan2f(y, x);
  switch (which) {
  case 0: return fabsf(r - 0.42f) - 0.115f;                                                     // A ring.
  case 1: { static const float p[][2] = {{0.12f, -0.62f}, {-0.36f, 0.08f}, {-0.05f, 0.08f}, {-0.14f, 0.62f}, {0.36f, -0.12f}, {0.05f, -0.12f}}; return polygon(p, 6, x, y); }  // Lightning.
  case 2: return spiky(x, y, 5, 0.62f, 0.27f);                                                  // A star.
  case 3: { float ray = fabsf(remainderf(a, 0.7854f)) * r; return fminf(r - 0.29f, fmaxf(fmaxf(ray - 0.055f, 0.38f - r), r - 0.6f)); }  // The sun.
  case 4: return fmaxf(r - 0.55f, 0.47f - hypotf(x - 0.26f, y + 0.12f));                        // The moon.
  case 5: { static const float p[][2] = {{-0.3f, -0.42f}, {0.3f, -0.42f}, {0.58f, -0.08f}, {0, 0.58f}, {-0.58f, -0.08f}}; return polygon(p, 5, x, y); }  // A gem.
  case 6: { float t = 0.42f + 0.09f * clamp(sinf(a * 8) * 4, -1, 1); return fmaxf(r - t, 0.19f - r); }  // A gear.
  case 7: { float ax = fabsf(remainderf(a + 1.5708f, 1.0472f)), u = r * cosf(ax), w = r * sinf(ax); return fminf(fmaxf(w - 0.045f, u - 0.6f), stroke(u, w, 0.34f, 0, 0.47f, 0.16f) - 0.045f); }  // Snow.
  case 8: { static const float p[][2] = {{0.02f, -0.66f}, {0.16f, -0.42f}, {0.36f, -0.18f}, {0.44f, 0.10f}, {0.38f, 0.36f}, {0.20f, 0.56f}, {-0.06f, 0.60f}, {-0.30f, 0.50f}, {-0.43f, 0.28f}, {-0.42f, 0.02f}, {-0.30f, -0.20f}, {-0.22f, -0.02f}, {-0.10f, -0.10f}, {-0.08f, -0.36f}};
    static const float hole[][2] = {{0.06f, 0.02f}, {0.17f, 0.22f}, {0.14f, 0.40f}, {-0.02f, 0.48f}, {-0.17f, 0.40f}, {-0.19f, 0.24f}, {-0.08f, 0.28f}}; return fmaxf(polygon(p, 14, x, y), 0.03f - polygon(hole, 7, x, y)); }  // Fire.
  default: { float w = 1e9f; for (int k = -1; k <= 1; k++) w = fminf(w, fabsf(y - k * 0.3f - 0.11f * sinf(x * 7 + k)) * 0.8f - 0.06f); return fmaxf(w, fabsf(x) - 0.55f + 0.12f * fabsf(y)); }  // Wind.
  }
}
static void icons(const char *path) {
  enum { SIDE = 256, COUNT = 10, FINE = 4 };
  static const V top[COUNT] = {{0.20f, 0.45f, 0.95f}, {0.98f, 0.76f, 0.12f}, {0.93f, 0.28f, 0.27f}, {1.0f, 0.60f, 0.15f}, {0.38f, 0.28f, 0.72f}, {0.12f, 0.75f, 0.45f}, {0.45f, 0.52f, 0.62f}, {0.35f, 0.78f, 0.95f}, {0.95f, 0.38f, 0.12f}, {0.20f, 0.72f, 0.72f}};
  FILE *f = fopen(path, "wb");
  int32_t head[3] = {COUNT, SIDE, SIDE};
  uint8_t order[16] = {0, 1, 2, 3, 4, 5, 6, 7, 8, 9};
  fwrite("SUIC", 1, 4, f), fwrite(head, 4, 3, f), fwrite(order, 1, 16, f);
  for (int n = 0; n < COUNT; n++) for (int y = 0; y < SIDE; y++) for (int x = 0; x < SIDE; x++) {
    V sum = v(0, 0, 0);
    float cover = 0;
    for (int s = 0; s < FINE * FINE; s++) {
      float px = (x + (s % FINE + 0.5f) / FINE) / SIDE * 2 - 1, py = (y + (s / FINE + 0.5f) / FINE) / SIDE * 2 - 1, r = hypotf(px, py);
      if (r > 0.94f) continue;
      V c = mix(top[n], mul(top[n], 0.35f), smooth(-0.8f, 0.9f, py + 0.25f * px));
      if (r > 0.80f) c = mix(v(1, 1, 1), v(0.62f, 0.68f, 0.80f), smooth(-0.9f, 0.9f, py));  // The rim.
      if (r > 0.80f && r < 0.825f) c = mul(top[n], 0.25f);
      if (r < 0.80f) {
        c = mix(c, v(1, 1, 1), 0.22f * smooth(0.02f, -0.02f, py + 0.12f + 0.25f * px * px) * smooth(0.8f, 0.72f, r));  // A gleam.
        float d = sign_of(n, px / 1.02f, py / 1.02f), shadow = sign_of(n, (px - 0.025f) / 1.02f, (py - 0.045f) / 1.02f);
        if (shadow < 0.02f) c = mul(c, 0.55f);
        if (d < 0.035f) c = mul(top[n], 0.22f);
        if (d < 0) c = mix(v(1, 1, 1), n == 0 ? v(1.0f, 0.70f, 0.08f) : mix(top[n], v(1, 1, 1), 0.55f), smooth(-0.5f, 0.6f, py));
      }
      sum = add(sum, c), cover += 1;
    }
    uint8_t p[4] = {0};
    if (cover) p[0] = (uint8_t)(clamp(sum.x / cover, 0, 1) * 255), p[1] = (uint8_t)(clamp(sum.y / cover, 0, 1) * 255), p[2] = (uint8_t)(clamp(sum.z / cover, 0, 1) * 255), p[3] = (uint8_t)(cover * 255 / (FINE * FINE));
    fwrite(p, 1, 4, f);
  }
  fclose(f);
  printf("%d icons\n", COUNT);
}

// --- The boost.
static void sound(const char *path) {
  enum { RATE = 32000, LENGTH = RATE * 2 };
  static float out[LENGTH][2];
  float most = 0;
  for (int side = 0; side < 2; side++) {
    float phase = 0, low = 0, band = 0, under = 0, under2 = 0;
    for (int i = 0; i < LENGTH; i++) {
      float t = (float)i / RATE, hiss = chance(i, side, 77) * 2 - 1;
      phase += 6.2831853f * (38 + 120 * expf(-t * 11)) / RATE;
      float hit = sinf(phase) * expf(-t * 4.2f) * smooth(0, 0.004f, t);
      under += (hiss - under) * 0.05f, under2 += (under - under2) * 0.05f;
      float blast = under2 * 9 * expf(-t * 5) * smooth(0, 0.003f, t);
      // Air: noise through a narrow band that rises quickly and then sinks.
      float tone = 380 + 2300 * smooth(0, 0.13f, t) * expf(-t * 1.5f), f = 2 * sinf(3.14159f * tone / RATE);
      low += f * band;
      float high = hiss - low - 0.55f * band;
      band += f * high;
      float air = band * smooth(0, 0.05f, t) * expf(-t * 1.9f) * (1 + 0.18f * sinf(t * 47 + side));
      float ring = (sinf(6.2831853f * 1240 * t * (1 + 0.12f * t)) + 0.6f * sinf(6.2831853f * 1863 * t)) * 0.05f * smooth(0, 0.02f, t) * expf(-t * 6);
      out[i][side] = (tanhf(hit * 1.7f) * 0.75f + blast * 0.6f + air * 0.42f + ring) * smooth(2, 1.7f, t);
      most = fmaxf(most, fabsf(out[i][side]));
    }
  }
  FILE *f = fopen(path, "wb");
  uint32_t bytes = LENGTH * 4, words[] = {36 + bytes, 16, RATE, RATE * 4, bytes};
  uint16_t form[] = {1, 2}, rest[] = {4, 16};
  fwrite("RIFF", 1, 4, f), fwrite(&words[0], 4, 1, f), fwrite("WAVEfmt ", 1, 8, f), fwrite(&words[1], 4, 1, f), fwrite(form, 2, 2, f), fwrite(&words[2], 4, 2, f), fwrite(rest, 2, 2, f), fwrite("data", 1, 4, f), fwrite(&words[4], 4, 1, f);
  for (int i = 0; i < LENGTH; i++) for (int s = 0; s < 2; s++) { int16_t w = (int16_t)(out[i][s] / most * 29000); fwrite(&w, 2, 1, f); }
  fclose(f);
  printf("%d samples of boost\n", LENGTH);
}

int main(int count, char **words) {
  if (count != 2) return fprintf(stderr, "make_art <folder>\n"), 2;
  char path[1024];
  snprintf(path, sizeof path, "%s/muestras-opciones.bin", words[1]), options(path);
  snprintf(path, sizeof path, "%s/iconos-partidas.bin", words[1]), icons(path);
  snprintf(path, sizeof path, "%s/boost-moderno-sonido.wav", words[1]), sound(path);
  return 0;
}
