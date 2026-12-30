// Redraws the interface's pictures larger (ui_sharp.h), with nothing known about what is in them.
//
// The picture is enlarged with a smooth curve, which leaves its edges blurred and stepped. Then,
// a few times over: each point is averaged with those along the edge it is on, which takes the
// steps out, and the two sides of the edge are pushed towards what is beyond them, which takes
// the blur out (a coherence-enhancing shock filter, after J. Weickert, 2003). Only where the
// picture itself has an edge: a glow or a shade that changes little by little stays as it is.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "ui_sharp.h"

enum { PARTS = 4, ROUNDS = 3, PUSHES = 3, LOW = 32 };

typedef struct { int w, h; float *part[PARTS], *look, *a, *b, *c, *spare, *strength; } Work;

static float clamp(float v, float low, float high) { return v < low ? low : v > high ? high : v; }

// The mean of the points up to `r` away, across and then down, three times over: near enough a bell curve.
static void soften(float *v, float *spare, int w, int h, int r) {
  const float share = 1.0f / (float)(2 * r + 1);
  for (int pass = 0; pass < 2; pass++) {
    for (int y = 0; y < h; y++) {
      const float *from = v + (size_t)y * w;
      float *to = spare + (size_t)y * w, sum = from[0] * (float)(r + 1);
      for (int x = 1; x <= r; x++) sum += from[x < w ? x : w - 1];
      for (int x = 0; x < w; x++) {
        to[x] = sum * share;
        sum += from[x + r + 1 < w ? x + r + 1 : w - 1] - from[x - r > 0 ? x - r : 0];
      }
    }
    for (int y = 0; y < h; y++) {
      float *to = v + (size_t)y * w;
      memset(to, 0, (size_t)w * sizeof *to);
      for (int k = -r; k <= r; k++) {
        const int row = y + k < 0 ? 0 : y + k >= h ? h - 1 : y + k;
        const float *from = spare + (size_t)row * w;
        for (int x = 0; x < w; x++) to[x] += from[x] * share;
      }
    }
  }
}

static float curve(float a, float b, float c, float d, float t) {  // Catmull and Rom's.
  return b + 0.5f * t * (c - a + t * (2 * a - 5 * b + 4 * c - d + t * (3 * (b - c) + d - a)));
}

static void enlarge(const float *small, int w, int h, int times, float *out, float *rows) {
  const int W = w * times, H = h * times;
  for (int y = 0; y < h; y++) {
    const float *s = small + (size_t)y * w;
    for (int x = 0; x < W; x++) {
      float at = ((float)x + 0.5f) / (float)times - 0.5f, whole = floorf(at);
      int i = (int)whole, last = w - 1;
#define AT(n, most) ((n) < 0 ? 0 : (n) > (most) ? (most) : (n))
      rows[(size_t)y * W + x] = curve(s[AT(i - 1, last)], s[AT(i, last)], s[AT(i + 1, last)], s[AT(i + 2, last)], at - whole);
    }
  }
  for (int y = 0; y < H; y++) {
    float at = ((float)y + 0.5f) / (float)times - 0.5f, whole = floorf(at), t = at - whole;
    int i = (int)whole, last = h - 1;
    const float *a = rows + (size_t)AT(i - 1, last) * W, *b = rows + (size_t)AT(i, last) * W, *c = rows + (size_t)AT(i + 1, last) * W, *d = rows + (size_t)AT(i + 2, last) * W;
    for (int x = 0; x < W; x++) out[(size_t)y * W + x] = clamp(curve(a[x], b[x], c[x], d[x], t), 0, 1);
  }
}

static float between(const float *v, int w, int h, float x, float y) {
  x = clamp(x, 0, (float)(w - 1)), y = clamp(y, 0, (float)(h - 1));
  int i = (int)x, j = (int)y, right = i + 1 < w, down = j + 1 < h ? w : 0;
  float fx = x - (float)i, fy = y - (float)j;
  const float *p = v + (size_t)j * w + i;
  return (p[0] * (1 - fx) + p[right] * fx) * (1 - fy) + (p[down] * (1 - fx) + p[down + right] * fx) * fy;
}

// What the eye goes by: how much there is, and of what color, in one number.
static void look(Work *k, int plain) {
  const size_t count = (size_t)k->w * k->h;
  if (plain) { memcpy(k->look, k->part[0], count * sizeof(float)); return; }
  for (size_t i = 0; i < count; i++) k->look[i] = 0.45f * k->part[3][i] + 0.55f * (0.35f * k->part[0][i] + 0.45f * k->part[1][i] + 0.2f * k->part[2][i]);
}

// Which way the edge goes at each point: `a`, `b` is the way across it, and `c` how clearly there is one.
static void find_edges(Work *k, int r) {
  const int w = k->w, h = k->h;
  float *u = k->strength;
  memcpy(u, k->look, (size_t)w * h * sizeof *u);
  soften(u, k->spare, w, h, 1);
  for (int y = 0; y < h; y++) {
    const float *here = u + (size_t)y * w, *over = u + (size_t)(y ? y - 1 : 0) * w, *under = u + (size_t)(y + 1 < h ? y + 1 : y) * w;
    for (int x = 0; x < w; x++) {
      float gx = here[x + 1 < w ? x + 1 : x] - here[x ? x - 1 : 0], gy = under[x] - over[x];
      size_t i = (size_t)y * w + x;
      k->a[i] = gx * gx, k->b[i] = gx * gy, k->c[i] = gy * gy;
    }
  }
  soften(k->a, k->spare, w, h, r), soften(k->b, k->spare, w, h, r), soften(k->c, k->spare, w, h, r);
  for (size_t i = 0; i < (size_t)w * h; i++) {
    float xx = k->a[i], xy = k->b[i], yy = k->c[i], half = (xx - yy) / 2, root = sqrtf(half * half + xy * xy), most = (xx + yy) / 2 + root;
    float vx = xy, vy = most - xx;
    if (fabsf(vx) + fabsf(vy) < 1e-9f) vx = xx >= yy, vy = xx < yy;
    float size = 1 / sqrtf(vx * vx + vy * vy + 1e-20f);
    k->a[i] = vx * size, k->b[i] = vy * size;
    k->c[i] = most > 1e-7f ? 2 * root / (xx + yy + 1e-9f) : 0;
  }
}

// Where the picture is clear its color is anything. It takes the color of what is beside it, so that
// an outline is only where the picture ends and not a change of color as well.
static void spread(float *small, int w, int h, float *weight) {
  const size_t few = (size_t)w * h;
  float *alpha = small + 3 * few, *old = weight + few;
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    // One half clear among others as clear is no outline but a pane, and its color is its own.
    const size_t at = (size_t)y * w + x;
    int alike = 0;
    for (int j = y ? y - 1 : 0; j <= y + 1 && j < h && alpha[at] > 0.08f; j++) for (int i = x ? x - 1 : 0; i <= x + 1 && i < w; i++) alike += fabsf(alpha[(size_t)j * w + i] - alpha[at]) < 0.03f;
    weight[at] = alpha[at] > 0.5f || alike > 3 ? 1 : alpha[at] * 0.01f;
  }
  for (int pass = 0; pass < 4; pass++) {
    memcpy(old, weight, few * sizeof *old);
    for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
      size_t at = (size_t)y * w + x;
      if (old[at] >= 0.5f) continue;
      float sum[3] = {0}, much = 0;
      for (int j = -1; j <= 1; j++) for (int i = -1; i <= 1; i++) {
        if (x + i < 0 || x + i >= w || y + j < 0 || y + j >= h) continue;
        size_t from = (size_t)(y + j) * w + (size_t)(x + i);
        if (old[from] < 0.5f) continue;
        for (int p = 0; p < 3; p++) sum[p] += small[p * few + from];
        much += 1;
      }
      if (much < 1) continue;
      for (int p = 0; p < 3; p++) small[p * few + at] = sum[p] / much;
      weight[at] = 1;
    }
  }
}

int ui_sharp_enlarge(const uint8_t *rgba, int width, int height, int times, uint8_t *out) {
  const size_t few = (size_t)width * height, count = few * times * times;
  Work k = {.w = width * times, .h = height * times};
  float *room = malloc((count * (PARTS * 2 + 7) + few * PARTS) * sizeof *room);
  if (!room) return 0;
  float *next = room, *other[PARTS], *small = room + count * (PARTS * 2 + 7);
  for (int p = 0; p < PARTS; p++) k.part[p] = next, next += count, other[p] = next, next += count;
  k.look = next, k.a = next + count, k.b = next + 2 * count, k.c = next + 3 * count, k.spare = next + 4 * count, k.strength = next + 5 * count;
  float *firm = next + 6 * count;
  // A picture of one color, light on dark: its four numbers are the same one.
  int plain = 1;
  for (size_t i = 0; i < few && plain; i++) plain = rgba[i * 4] == rgba[i * 4 + 1] && rgba[i * 4] == rgba[i * 4 + 2] && rgba[i * 4] == rgba[i * 4 + 3];
  const int parts = plain ? 1 : PARTS;
  for (size_t i = 0; i < few; i++) for (int p = 0; p < PARTS; p++) small[p * few + i] = (float)rgba[i * 4 + p] / 255;
  if (!plain) spread(small, width, height, k.spare);
  for (int p = 0; p < parts; p++) enlarge(small + p * few, width, height, times, k.part[p], k.spare);
  // How much of an edge the picture has around each point, before anything is changed.
  for (int y = 0; y < height; y++) for (int x = 0; x < width; x++) {
    float most = 0;
    int seen = plain;
    for (int j = y - 1; j <= y + 1 && !seen; j++) for (int i = x - 1; i <= x + 1; i++) seen |= small[3 * few + (size_t)AT(j, height - 1) * width + AT(i, width - 1)] > 0.03f;
    for (int p = 0; p < parts && seen; p++) {
      const float *s = small + p * few;
#define SMALL(i, j) s[(size_t)AT(j, height - 1) * width + AT(i, width - 1)]
      float across = fabsf(SMALL(x + 1, y) - SMALL(x - 1, y)), down = fabsf(SMALL(x, y + 1) - SMALL(x, y - 1));
      float ridge = fmaxf(fabsf(2 * SMALL(x, y) - SMALL(x + 1, y) - SMALL(x - 1, y)), fabsf(2 * SMALL(x, y) - SMALL(x, y + 1) - SMALL(x, y - 1))) * 0.7f;
      most = fmaxf(most, fmaxf(ridge, fmaxf(across, down)));
    }
    // A color nobody sees has no edges.
    float v = clamp((most - 0.17f) / 0.20f, 0, 1);
    k.strength[(size_t)y * width + x] = v * v * (3 - 2 * v);
  }
  enlarge(k.strength, width, height, times, firm, k.spare);

  // The words of a low picture have strokes a point or two wide, which more than a little would fill in.
  const int fine = height <= LOW, lowest = height <= LOW / 2, rounds = lowest ? 1 : fine ? 2 : ROUNDS, pushes = lowest ? 1 : PUSHES;
  const int w = k.w, h = k.h;
  for (int round = 0; round < rounds; round++) {
    look(&k, plain);
    find_edges(&k, times * 3 / 4);
    // Along the edge, as far as a pixel and a half of the original's.
    const float reach = (float)times * (fine ? 0.5f : round ? 1.0f : 1.6f);
    enum { TASTES = 3 };
    for (int p = 0; p < parts; p++) {
      const float *v = k.part[p];
      for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
        size_t i = (size_t)y * w + x;
        float far = reach * k.c[i] * k.c[i] * firm[i];
        if (far < 0.3f) { other[p][i] = v[i]; continue; }
        float sum = v[i], weight = 1, dx = -k.b[i], dy = k.a[i];
        for (int t = 1; t <= TASTES; t++) {
          float d = far * (float)t / TASTES, much = 1 - 0.25f * (float)t;
          sum += much * (between(v, w, h, (float)x + dx * d, (float)y + dy * d) + between(v, w, h, (float)x - dx * d, (float)y - dy * d)), weight += 2 * much;
        }
        other[p][i] = sum / weight;
      }
      float *swap = k.part[p];
      k.part[p] = other[p], other[p] = swap;
    }
    for (int push = 0; push < pushes; push++) {
      look(&k, plain);
      soften(k.look, k.spare, w, h, times / 4 > 0 ? times / 4 : 1);
      for (int p = 0; p < parts; p++) {
        const float *v = k.part[p];
        for (int y = 0; y < h; y++) {
          const int up = y ? -w : 0, down = y + 1 < h ? w : 0;
          for (int x = 0; x < w; x++) {
            size_t i = (size_t)y * w + x;
            if (firm[i] < 0.02f) { other[p][i] = v[i]; continue; }
            const int left = x ? -1 : 0, right = x + 1 < w;
            // Whether the point is on the edge's low side or its high one.
            const float *u = k.look + i;
            float a = k.a[i], b = k.b[i];
            float xx = u[right] - 2 * u[0] + u[left], yy = u[down] - 2 * u[0] + u[up], xy = (u[down + right] - u[down + left] - u[up + right] + u[up + left]) / 4;
            float bend = a * a * xx + 2 * a * b * xy + b * b * yy, much = clamp(fabsf(bend) * 60, 0, 1) * firm[i];
            const float *q = v + i;
            float low = fminf(fminf(q[left], q[right]), fminf(q[up], q[down])), high = fmaxf(fmaxf(q[left], q[right]), fmaxf(q[up], q[down]));
            // How much there is and what color it is each go their own way, as a dark letter on a light
            // frame has them run against each other. The colors go together, or the edge would have others.
            float own = 0;
            for (int o = p < 3 ? 0 : 3; o < (p < 3 && !plain ? 3 : p + 1); o++) {
              const float *z = k.part[o] + i;
              own += a * a * (z[right] - 2 * z[0] + z[left]) + b * b * (z[down] - 2 * z[0] + z[up]) + 2 * a * b * (z[down + right] - z[down + left] - z[up + right] + z[up + left]) / 4;
            }
            float to = own > 0 ? fminf(low, q[0]) : fmaxf(high, q[0]);
            other[p][i] = q[0] + (to - q[0]) * 0.55f * much;
          }
        }
      }
      for (int p = 0; p < parts; p++) { float *swap = k.part[p]; k.part[p] = other[p], other[p] = swap; }
    }
  }
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    size_t i = (size_t)y * w + x;
    uint8_t *to = out + i * 4;
    if (plain) { to[0] = to[1] = to[2] = to[3] = (uint8_t)(clamp(k.part[0][i], 0, 1) * 255 + 0.5f); continue; }
    for (int p = 0; p < PARTS; p++) to[p] = (uint8_t)(clamp(k.part[p][i], 0, 1) * 255 + 0.5f);
  }
  free(room);
  return 1;
}

// The map's labels with a photograph: two across, each 128 by 32, with a frame, an arrowhead at the
// left and a word at the top left. Told by the frame, a light blue line down each label's side.
enum { LABEL_WIDE = 128, LABEL_HIGH = 32, WORD_FROM = 14, WORD_HIGH = 15 };

static int is_label(const uint8_t *rgba, int width, int x, int y) {
  int blue = 0;
  for (int row = 6; row < 26; row++) {
    const uint8_t *p = rgba + ((size_t)(y + row) * width + x + 1) * 4;
    blue += p[3] > 200 && p[2] > 170 && p[2] > p[0] + 40;
  }
  return blue >= 18;
}

// Where the word ends: its letters are dark blue.
static int word_end(const uint8_t *rgba, int width, int x, int y) {
  int end = WORD_FROM;
  for (int i = WORD_FROM; i < LABEL_WIDE - 3 && i < end + 12; i++) {
    int ink = 0;
    for (int row = 3; row < WORD_HIGH - 1; row++) {
      const uint8_t *p = rgba + ((size_t)(y + row) * width + x + i) * 4;
      ink += p[0] < 70 && p[1] > 20 && p[1] < 120 && p[2] > 70 && p[2] < 205 && p[2] > p[1] + 40;
    }
    if (ink >= 3) end = i;
  }
  return end > WORD_FROM ? end + 3 : WORD_FROM;
}

int ui_sharp_is_labels(const uint8_t *rgba, int width, int height) { return width == LABEL_WIDE * 2 && height >= LABEL_HIGH && !(height % LABEL_HIGH) && is_label(rgba, width, 0, 0); }

int ui_sharp_labels(const uint8_t *rgba, int width, int height, int times, uint8_t *out) {
  if (!ui_sharp_is_labels(rgba, width, height)) return 0;
  const size_t count = (size_t)width * height;
  float *room = malloc((count + count * times * times * 2) * sizeof *room);
  if (!room) return 0;
  // The photograph, enlarged and no more, over what was sharpened.
  float *small = room, *large = room + count, *rows = large + count * times * times;
  for (int p = 0; p < 3; p++) {
    for (size_t i = 0; i < count; i++) small[i] = (float)rgba[i * 4 + p] / 255;
    enlarge(small, width, height, times, large, rows);
    for (int top = 0; top < height; top += LABEL_HIGH) for (int left = 0; left < width; left += LABEL_WIDE) {
      if (!is_label(rgba, width, left, top)) continue;
      const float end = (float)word_end(rgba, width, left, top);
      for (int y = 0; y < LABEL_HIGH * times; y++) for (int x = 0; x < LABEL_WIDE * times; x++) {
        float px = ((float)x + 0.5f) / (float)times, py = ((float)y + 0.5f) / (float)times;
        float frame = fminf(fminf(px, LABEL_WIDE - px), fminf(py, LABEL_HIGH - py));
        float word = fminf(end - px, WORD_HIGH + 1 - py), arrow = 12 - px;
        float photo = 1 - clamp(fmaxf(fmaxf(word, arrow), 3 - frame), 0, 1);
        size_t i = ((size_t)(top * times + y) * width * times + (size_t)(left * times + x));
        out[i * 4 + p] = (uint8_t)((float)out[i * 4 + p] * (1 - photo) + large[i] * 255 * photo + 0.5f);
      }
    }
  }
  free(room);
  return 1;
}

// The long arcs. They have few points of their own for how flat they are, one step every ten or
// twenty across, which no filter as small as a letter takes out. So their edges are followed from
// one side to the other, a curve is fitted to each as it goes, and they are filled in again.
enum { MOST_EDGES = 32, AROUND = 18 };
typedef struct { int from, to, corner; float *y; } Edge;

static float brightness(const uint8_t *p) { return (float)(p[0] + p[1] + p[2]) / 765 * (float)p[3] / 255; }

// Where a side of the sheet turns into the arc: a corner, which isn't to be rounded off.
static void find_corner(Edge *e) {
  enum { NEAR = 6 };
  float most = 0.45f;
  for (int x = e->from + NEAR; x <= e->to - NEAR; x++) {
    float turn = fabsf(e->y[x + NEAR] - 2 * e->y[x] + e->y[x - NEAR]) / NEAR;
    if (turn > most) most = turn, e->corner = x;
  }
}

// The curve y = a + bx + cx^2 nearest to the edge's points around `at`, there.
static float fitted(const Edge *e, float at) {
  double s[5] = {0}, t[3] = {0};
  int from = (int)at - AROUND, to = (int)at + AROUND;
  if (from < e->from) from = e->from;
  if (to > e->to) to = e->to;
  if (e->corner) { if (at < (float)e->corner) { if (to > e->corner) to = e->corner; } else if (from < e->corner) from = e->corner; }
  if (to - from < 4) return e->y[(int)clamp(at, (float)e->from, (float)e->to)];
  for (int x = from; x <= to; x++) {
    double d = (double)((float)x - at), far = d / (AROUND + 1), much = 1 - far * far, power = much;
    for (int i = 0; i < 5; i++) s[i] += power, power *= d;
    t[0] += much * e->y[x], t[1] += much * d * e->y[x], t[2] += much * d * d * e->y[x];
  }
  double whole = s[0] * (s[2] * s[4] - s[3] * s[3]) - s[1] * (s[1] * s[4] - s[3] * s[2]) + s[2] * (s[1] * s[3] - s[2] * s[2]);
  if (fabs(whole) < 1e-6) return e->y[(int)at];
  return (float)((t[0] * (s[2] * s[4] - s[3] * s[3]) - s[1] * (t[1] * s[4] - s[3] * t[2]) + s[2] * (t[1] * s[3] - s[2] * t[2])) / whole);
}

int ui_sharp_arcs(const uint8_t *rgba, int width, int height, int times, uint8_t *out) {
  enum { MOST_RUNS = 8 };
  Edge edges[MOST_EDGES][2];  // The top and the bottom of each arc.
  float peak[MOST_EDGES];
  int count = 0, going[MOST_RUNS], goings = 0;
  float *room = malloc((size_t)MOST_EDGES * 2 * width * sizeof *room);
  if (!room) return 0;
  for (int x = 0; x < width; x++) {
    int now[MOST_RUNS], nows = 0;
#define V(y) ((y) < 0 || (y) >= height ? 0 : brightness(rgba + ((size_t)(y) * width + x) * 4))
    for (int y = 0; y < height && nows < MOST_RUNS; y++) {
      const float half = 0.4f;
      if (V(y) < half) continue;
      int end = y;
      float most = V(y);
      while (end + 1 < height && V(end + 1) >= half) end++, most = fmaxf(most, V(end));
      // Where it starts and ends, as much into the points beside it as they have of it.
      float top = (float)y - V(y - 1) / most + (1 - V(y) / most) * (end > y), bottom = (float)(end + 1) + V(end + 1) / most - (1 - V(end) / most) * (end > y);
      int which = -1;
      for (int g = 0; g < goings; g++) {
        const Edge *e = edges[going[g]];
        if (e[0].to == x - 1 && fabsf(e[0].y[x - 1] - top) < 5 && fabsf(e[1].y[x - 1] - bottom) < 5) which = going[g];
      }
      if (which < 0) {
        if (count == MOST_EDGES) { free(room); return 0; }
        which = count++, peak[which] = 0;
        for (int s = 0; s < 2; s++) edges[which][s] = (Edge){x, x, 0, room + ((size_t)which * 2 + s) * width};
      }
      edges[which][0].y[x] = top, edges[which][1].y[x] = bottom, edges[which][0].to = edges[which][1].to = x;
      peak[which] = fmaxf(peak[which], most);
      now[nows++] = which, y = end;
    }
    memcpy(going, now, sizeof now), goings = nows;
  }
  for (int i = 0; i < count; i++) find_corner(&edges[i][0]), find_corner(&edges[i][1]);
  const int w = width * times, h = height * times;
  float *filled = calloc((size_t)w * h, sizeof *filled);
  if (!filled) { free(room); return 0; }
  for (int i = 0; i < count; i++) for (int x = edges[i][0].from * times; x < (edges[i][0].to + 1) * times; x++) {
    float at = ((float)x + 0.5f) / (float)times - 0.5f, top = fitted(&edges[i][0], at) * (float)times, bottom = fitted(&edges[i][1], at) * (float)times;
    for (int y = (int)clamp(top - 1, 0, (float)h); y < h && (float)y < bottom + 1; y++)
      filled[(size_t)y * w + x] = fmaxf(filled[(size_t)y * w + x], peak[i] * clamp(fminf(bottom, (float)(y + 1)) - fmaxf(top, (float)y), 0, 1));
  }
  for (int y = 0; y < h; y++) for (int x = 0; x < w; x++) {
    const uint8_t *was = rgba + ((size_t)(y / times) * width + x / times) * 4;
    uint8_t *to = out + ((size_t)y * w + x) * 4, value = (uint8_t)(filled[(size_t)y * w + x] * 255 + 0.5f);
    // White with more or less of it, or lighter and darker with all of it.
    int solid = was[3] == 255 && brightness(was) < 0.9f;
    for (int near = -2; near <= 2 && !solid; near++) {
      int row = y / times + near;
      if (row >= 0 && row < height) { const uint8_t *p = rgba + ((size_t)row * width + x / times) * 4; solid = p[3] == 255 && p[0] < 200; }
    }
    to[0] = to[1] = to[2] = solid ? value : 255, to[3] = solid ? 255 : value;
  }
  free(filled), free(room);
  return 1;
}
