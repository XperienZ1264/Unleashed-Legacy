// Sonic Unleashed's boost gauge for the modern boost (boost_bar.h): one bar that drains
// smoothly, like the Xbox 360's "ring energy", in place of the Wii's row of whole cells. It
// keeps the cells' light blue, so it still looks like the Wii's HUD, and a spark at its end
// flickers while it drains, as if burning it away.
//
// The gauge is three pictures of the game's HUD, known by their pixels' bytes:
// - the cells, lit for each whole segment, drawn last: painted clear;
// - the empty slots with their dividers, a piece of a larger sheet: that piece painted clear;
// - a line as long as the whole gauge, drawn first and so hidden under the slots until now:
//   painted as the bar, light blue as far as the gauge is full and dark beyond.
// The temples of Gaia have counters of their own, whose cells and slots are other pictures laid out
// in the same way; the line is the same one.
// The game says how full the gauge is (boost_bar_level), and the line is painted again when
// that changes. The slots' window is slanted and a little lower than the line, which is a
// plain rectangle: the line's corners are moved to the window's (boost_bar_shape), so it
// fills it to the edges, with the window's right end cap painted clear too. Until the game says so, which it does only with the modern boost on, the
// pictures stay the Wii's.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "badges.h"
#include "boost_bar.h"
#include "gx_backend.h"
#include "super_sonic.h"
#include "timeline.h"

enum { FORMAT_RGB5A3 = 5, FORMAT_C8 = 9 };
enum { PICTURE_CELLS, PICTURE_SLOTS, PICTURE_LINE, PICTURE_TEMPLE_CELLS, PICTURE_TEMPLE_SLOTS, PICTURES };
static const uint64_t image_hash[PICTURES] = {0x54f014d3f1bda2b2ull, 0xdbc1f15b83327dda, 0x7b6b830907dbbf83ull,
                                               0x143200042fe30532ull, 0x2088b8e2a952b087ull};
static const struct { int format, side; } kinds[PICTURES] = {{FORMAT_C8, 64}, {FORMAT_C8, 64}, {FORMAT_RGB5A3, 32},
                                                               {FORMAT_C8, 64}, {FORMAT_C8, 64}};
// The dividers' piece of the slots' sheet, in its pixels: what the game draws them from, from
// the window's left end cap to its right one.
enum { SLOTS_LEFT = 35, SLOTS_RIGHT = 64, SLOTS_TOP = 16, SLOTS_BOTTOM = 24 };
// The window's corners from the line's, in the HUD's 640 by 480 units, measured on a
// 2080-wide picture with the line hidden: its edges lean 0.38 to the left for each unit
// down, its inside runs from 406.7 to 414.6, and the line goes a little under the window's
// light rim all round, which is drawn over it.
static const float corner_x[2][2] = {{-0.44f, 3.60f}, {-3.69f, 0.35f}};  // [bottom][right]
static const float top_down = 0.3f, bottom_down = 0.9f;
// The bar as painted: the game draws the top quarter of the line's picture, so the colours go
// down a quarter of it (SHOWN rows) and repeat below.
enum { BAR_WIDE = 512, BAR_HIGH = 128, SHOWN = BAR_HIGH / 4, STEPS = 512 };
// The spark at the bar's end: while the gauge drains it flickers to a new shape every
// FLICKER frames, out of SHAPES, as if it burnt the bar away.
enum { FLICKER = 2, SHAPES = 8, DRAINING_FRAMES = 12 };

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static int told;     // The game has said how full the gauge is: the modern boost is on.
static int filled;   // How full, in STEPS.
static int shape;    // Which shape the spark has now.
static int frames, last_drop;  // Frames the game has told, and the last one the gauge went down in.
static uint32_t image_at[PICTURES];
static _Atomic uint32_t line_at_address;  // The line's, looked at without the lock: every draw of four corners asks.
// Super Sonic's bar is of gold, and always full: he spends rings. Light runs along it, and it beats as a heart does, two
// beats and a rest, harder and faster in his boost.
static int gold;                          // Whether it is his.
static int painting;                      // Counts the pictures of it.
static float runs, beats, beat, force;    // How far the light has run and the heart has beaten, how strong the beat is now, and his boost.
static uint64_t told_at;
// The slots' sheet has the head beside the count of lives too, in its first corner. For Super Sonic it is made larger, with
// his head there, drawn as sharp as the screen shows it.
enum { SHEET_TIMES = 8, SHEET_SIDE = 64 * SHEET_TIMES, HEAD_WIDE = 32, HEAD_HIGH = 29 };
static uint8_t sheet[SHEET_SIDE * SHEET_SIDE * 4];
static uint8_t bar[BAR_WIDE * BAR_HIGH * 4], clear[4 * 4 * 4];

int video_settings_modern(void);

void boost_bar_level(float level) {
  if (!video_settings_modern()) return;  // Switched to the original just now, halfway through the game's frame.
  int steps = (int)lrintf((level < 0 ? 0 : level > 1 ? 1 : level) * STEPS);
  pthread_mutex_lock(&lock);
  told = 1;
  frames++;
  if (steps < filled) last_drop = frames;
  if (frames - last_drop < DRAINING_FRAMES && frames % FLICKER == 0) shape = (shape + 1) % SHAPES;
  filled = steps;
  gold = super_sonic_shown();
  if (gold) {
    const uint64_t now = host_nanoseconds();
    const float seconds = now - told_at < 100000000ull ? (float)(now - told_at) / 1e9f : 1.0f / 60;
    told_at = now, force = super_sonic_boosts();
    runs += seconds * (0.55f + 1.25f * force), beats += seconds * (0.85f + 1.5f * force);
    runs -= runs >= 1024 ? 1024 : 0, beats -= floorf(beats);
    const float first = (beats - 0.12f) / 0.075f, second = (beats - 0.36f) / 0.09f;
    beat = expf(-first * first) + 0.7f * expf(-second * second);
    if (frames % FLICKER == 0) painting = (painting + 1) & 0xffff;
  }
  pthread_mutex_unlock(&lock);
}

void boost_bar_forget(void) {
  pthread_mutex_lock(&lock);
  told = 0;
  pthread_mutex_unlock(&lock);
}

uint64_t boost_bar_key(uint32_t address) {
  uint64_t key = 0;
  pthread_mutex_lock(&lock);
  for (int i = 0; i < PICTURES; i++)
    if (told && image_at[i] && image_at[i] == (address & 0x3fffffff))
      key = 1 + (i == PICTURE_LINE && gold ? 1u << 20 | (uint64_t)painting : i == PICTURE_SLOTS && gold ? 1u << 21 : i == PICTURE_LINE ? ((uint64_t)filled + 1) * SHAPES + (uint64_t)shape : 0);
  pthread_mutex_unlock(&lock);
  return key * 0x9e3779b97f4a7c15ull;
}

static void put(uint8_t *pixel, uint32_t rgb, float alpha) {
  pixel[0] = (uint8_t)(rgb >> 16), pixel[1] = (uint8_t)(rgb >> 8), pixel[2] = (uint8_t)rgb, pixel[3] = (uint8_t)lrintf(alpha * 255);
}

static uint32_t blend(uint32_t a, uint32_t b, float t) {
  uint32_t out = 0;
  for (int shift = 0; shift < 24; shift += 8) {
    float x = (float)(a >> shift & 255), y = (float)(b >> shift & 255);
    out |= (uint32_t)lrintf(x + (y - x) * t) << shift;
  }
  return out;
}

// A small number from 0 to 1 that stays the same for the same row and shape.
static float noise(int row, int which) {
  uint32_t h = (uint32_t)row * 0x9e3779b1u ^ (uint32_t)which * 0x85ebca6bu;
  h ^= h >> 15, h *= 0x2c1b3c6du, h ^= h >> 12;
  return (float)(h & 0xffff) / 65535.0f;
}

static float smooth(float edge0, float edge1, float x) {
  float t = (x - edge0) / (edge1 - edge0);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

// Bright light blue, deeper at its top and bottom edges with a pale shine across its middle;
// the empty part slate grey; and where they meet, a jagged white spark with a blue glow.
static void paint_bar(int steps, int which) {
  float end = (float)steps / STEPS * BAR_WIDE;
  // The spark's edge, row by row: a jagged line that wanders a few pixels either way.
  float edge[SHOWN], wander = 0;
  for (int y = 0; y < SHOWN; y++) {
    wander = wander * 0.45f + (noise(y, which) - 0.5f) * 16.0f;
    edge[y] = end + wander;
  }
  for (int y = 0; y < BAR_HIGH; y++) {
    int row = y % SHOWN;
    float down = (float)row / (SHOWN - 1);  // 0 at the top, 1 at the bottom.
    float rim = smooth(0.0f, 0.18f, down) * smooth(1.0f, 0.82f, down);  // 0 at the edges.
    float shine = expf(-(down - 0.38f) * (down - 0.38f) / 0.012f);
    uint32_t blue = blend(blend(0x1670c8, 0x36cfff, rim), 0xd4fbff, shine * 0.8f);
    uint32_t grey = blend(blend(0x1c232c, 0x3a4552, rim), 0x55616e, shine * 0.35f);
    for (int x = 0; x < BAR_WIDE; x++) {
      uint8_t *pixel = bar + (y * BAR_WIDE + x) * 4;
      float past = x - edge[row];  // Pixels beyond the spark's edge: negative inside the bar.
      if (steps == 0) past = x + 100.0f;
      if (past < 0) {
        // Inside: whiter towards the spark.
        float heat = expf(past / 9.0f);
        put(pixel, blend(blue, 0xffffff, heat * 0.85f), 1);
      } else {
        // Beyond: the grey, with the spark's blue glow fading over a few pixels.
        float glow = steps == 0 ? 0 : expf(-past / 7.0f);
        put(pixel, blend(blend(grey, 0x6fe4ff, glow * 0.9f), 0xffffff, glow * glow * 0.6f), 0.92f + 0.08f * glow);
      }
    }
  }
}

// The same bar in gold. Two waves of light run along it to the right, and a narrow gleam with them; a beat makes it all
// brighter, most of all in the middle.
static void paint_gold(float run, float beating, float boost) {
  const float strong = beating * (0.45f + 0.55f * boost), gleam = (run * 0.9f - floorf(run * 0.9f)) * 1.6f - 0.3f;
  float wave[BAR_WIDE], sharp[BAR_WIDE];
  for (int x = 0; x < BAR_WIDE; x++) {
    const float along = (float)x / BAR_WIDE;
    wave[x] = 0.5f + 0.3f * sinf((along * 2.5f - run * 1.3f) * 6.2831853f) + 0.2f * sinf((along * 6.5f - run * 2.9f) * 6.2831853f);
    sharp[x] = expf(-(along - gleam) * (along - gleam) / 0.0022f);
  }
  for (int y = 0; y < SHOWN; y++) {
    const float down = (float)y / (SHOWN - 1), rim = smooth(0.0f, 0.22f, down) * smooth(1.0f, 0.74f, down);
    const float shine = expf(-(down - 0.36f) * (down - 0.36f) / (0.010f + 0.03f * strong));
    const int lean = (int)((0.5f - down) * 40);
    for (int x = 0; x < BAR_WIDE; x++) {
      const int at = x - lean < 0 ? 0 : x - lean >= BAR_WIDE ? BAR_WIDE - 1 : x - lean;
      uint32_t color = blend(0xb04400, blend(0xf07a00, 0xffc010, wave[at]), rim);
      color = blend(color, 0xffeb90, shine * (0.25f + 0.45f * wave[at]));
      color = blend(color, 0xfffbe6, sharp[at] * (0.4f + 0.55f * rim));
      const float lit = strong * (0.15f + 0.6f * shine);
      put(bar + (y * BAR_WIDE + x) * 4, blend(color, 0xfff4c0, lit > 0.75f ? 0.75f : lit), 1);
    }
  }
  for (int y = SHOWN; y < BAR_HIGH; y += SHOWN) memcpy(bar + y * BAR_WIDE * 4, bar, SHOWN * BAR_WIDE * 4);
}

// ---- The light around it: a glow as far from its edges all round, and sparks that rise from it, added to the picture.
enum { GLOW_WIDE = 512, GLOW_HIGH = 128, SPARK_SIDE = 64, SPARKS = 14 };
#define GLOW_OUT 15.0f      // How far it reaches, in the HUD's units down, and across, where they are longer.
#define ACROSS 0.75f
static float line_at[4][3];  // The bar's corners: above and below, left and right.
static int line_seen, line_matrix;
static GxTexture *glow_picture, *spark_picture;
static float glow_long;

static float away(const float corner[4][2], float x, float y) {
  float best = 1e9f;
  int inside = 1;
  for (int i = 0; i < 4; i++) {
    const float *a = corner[i], *b = corner[(i + 1) & 3], ex = b[0] - a[0], ey = b[1] - a[1], dx = x - a[0], dy = y - a[1];
    float along = (dx * ex + dy * ey) / (ex * ex + ey * ey);
    along = along < 0 ? 0 : along > 1 ? 1 : along;
    const float ox = dx - ex * along, oy = dy - ey * along;
    best = fminf(best, ox * ox + oy * oy);
    if (ex * dy - ey * dx < 0) inside = 0;
  }
  return inside ? 0 : sqrtf(best);
}
static void paint_lights(float left, float top, float wide, float high) {
  static uint8_t glow[GLOW_WIDE * GLOW_HIGH * 4], spark[SPARK_SIDE * SPARK_SIDE * 4];
  float corner[4][2];
  static const int order[4] = {0, 1, 3, 2};  // Round it, from the left above.
  for (int i = 0; i < 4; i++) corner[i][0] = (line_at[order[i]][0] - left) / ACROSS, corner[i][1] = line_at[order[i]][1] - top;
  for (int y = 0; y < GLOW_HIGH; y++) for (int x = 0; x < GLOW_WIDE; x++) {
    const float far = away(corner, ((float)x + 0.5f) / GLOW_WIDE * wide / ACROSS, ((float)y + 0.5f) / GLOW_HIGH * high);
    const float end = smooth(GLOW_OUT, GLOW_OUT * 0.55f, far), much = (0.62f * expf(-far / 2.4f) + 0.38f * expf(-far / 6.5f)) * end * smooth(-1, 1.4f, far);
    put(glow + (y * GLOW_WIDE + x) * 4, blend(0xff8000, 0xffc840, much), much);
  }
  for (int y = 0; y < SPARK_SIDE; y++) for (int x = 0; x < SPARK_SIDE; x++) {
    const float u = fabsf((float)x + 0.5f - SPARK_SIDE / 2) / (SPARK_SIDE / 2), v = fabsf((float)y + 0.5f - SPARK_SIDE / 2) / (SPARK_SIDE / 2), r = sqrtf(u * u + v * v);
    const float star = expf(-u * 5 - v * 34) + expf(-v * 5 - u * 34) + 0.9f * expf(-r * r * 60) + 0.25f * expf(-r * r * 9);
    const float much = fminf(star, 1) * smooth(1, 0.7f, r);
    put(spark + (y * SPARK_SIDE + x) * 4, blend(0xffb428, 0xffffff, much), much);
  }
  if (!glow_picture) glow_picture = gx_backend->texture_create(), spark_picture = gx_backend->texture_create();
  gx_backend->texture_upload(glow_picture, GLOW_WIDE, GLOW_HIGH, 1, glow);
  gx_backend->texture_upload(spark_picture, SPARK_SIDE, SPARK_SIDE, 1, spark);
}

int boost_bar_shine(void) {
  static Vertex light[(2 + SPARKS) * 6];
  if (!line_seen) return 0;
  line_seen = 0;
  pthread_mutex_lock(&lock);
  const int his = told && gold;
  const float run = runs, strong = beat * (0.45f + 0.55f * force), boost = force;
  pthread_mutex_unlock(&lock);
  if (!his) return 0;
  const float depth = line_at[0][2], left = fminf(line_at[0][0], line_at[2][0]) - GLOW_OUT * ACROSS, right = fmaxf(line_at[1][0], line_at[3][0]) + GLOW_OUT * ACROSS;
  const float top = line_at[0][1] - GLOW_OUT, bottom = line_at[2][1] + GLOW_OUT;
  if (right - left < 4 * GLOW_OUT || bottom <= top) return 0;
  if (!glow_picture || fabsf(glow_long - (right - left)) > 2) glow_long = right - left, paint_lights(left, top, right - left, bottom - top);
  float view[3][4];
  memcpy(view, &gx.xf[line_matrix * 4], sizeof view);
  int count = 0;
  #define CORNER(x, y, u, v, much) do { Vertex *p = &light[count++]; memset(p, 0, sizeof *p); \
    for (int i = 0; i < 3; i++) p->position[i] = view[i][0] * (x) + view[i][1] * (y) + view[i][2] * depth + view[i][3]; \
    for (int i = 0; i < 3; i++) p->color[0][i] = 1; p->color[0][3] = (much) > 1 ? 1 : (much), p->uv[0][0] = (u), p->uv[0][1] = (v); } while (0)
  #define PATCH(l, t, r, b, much) do { CORNER(l, t, 0, 0, much); CORNER(l, b, 0, 1, much); CORNER(r, t, 1, 0, much); CORNER(r, t, 1, 0, much); CORNER(l, b, 0, 1, much); CORNER(r, b, 1, 1, much); } while (0)
  PATCH(left, top, right, bottom, 0.5f + 0.2f * boost + 0.5f * strong);
  const float more = 5 * strong;  // It swells with each beat.
  if (strong > 0.05f) PATCH(left - more, top - more, right + more, bottom + more, 0.75f * strong);
  gx_draw_lights(glow_picture, light, count, 1);
  count = 0;
  for (int i = 0; i < SPARKS; i++) {
    const float turn = run * (0.5f + 0.4f * noise(i, 3)) + noise(i, 1), life = turn - floorf(turn);
    const int which = i + SPARKS * ((int)turn & 63);
    const float along = noise(which, 5), rise = life * (9 + 9 * noise(which, 6)), much = 4 * life * (1 - life) * (0.55f + 0.45f * boost);
    const float x = line_at[0][0] + (line_at[1][0] - line_at[0][0]) * along - rise * 0.5f * boost, y = line_at[0][1] + 5 - rise, size = (2.6f + 3.2f * noise(which, 7)) * (1 + 0.4f * strong);
    PATCH(x - size * ACROSS, y - size, x + size * ACROSS, y + size, much);
  }
  gx_draw_lights(spark_picture, light, count, 1);
  #undef PATCH
  #undef CORNER
  return 1;
}

static void paint_sheet(const uint8_t *from) {
  UiCanvas canvas = {0};
  for (int y = 0; y < SHEET_SIDE; y++) for (int x = 0; x < SHEET_SIDE; x++) {
    // As the graphics chip makes it larger, from the four points about each.
    const float u = ((float)x + 0.5f) / SHEET_TIMES - 0.5f, v = ((float)y + 0.5f) / SHEET_TIMES - 0.5f, fx = u - floorf(u), fy = v - floorf(v);
    const int left = u < 0 ? 0 : (int)u, top = v < 0 ? 0 : (int)v, right = left < 63 && u >= 0 ? left + 1 : left, low = top < 63 && v >= 0 ? top + 1 : top;
    uint8_t *to = sheet + (y * SHEET_SIDE + x) * 4;
    if (x < HEAD_WIDE * SHEET_TIMES && y < HEAD_HIGH * SHEET_TIMES) { memset(to, 0, 4); continue; }
    for (int i = 0; i < 4; i++) {
      const float a = from[(top * 64 + left) * 4 + i], b = from[(top * 64 + right) * 4 + i], c = from[(low * 64 + left) * 4 + i], d = from[(low * 64 + right) * 4 + i];
      to[i] = (uint8_t)lrintf((a * (1 - fx) + b * fx) * (1 - fy) + (c * (1 - fx) + d * fx) * fy);
    }
  }
  canvas.pixels = sheet, canvas.width = canvas.height = SHEET_SIDE, canvas.scale = SHEET_TIMES;
  badge_super(&canvas, 0, 0, 32);
  // What was drawn has its colors by their alpha, and the game's pictures don't.
  for (int y = 0; y < HEAD_HIGH * SHEET_TIMES; y++) for (int x = 0; x < HEAD_WIDE * SHEET_TIMES; x++) {
    uint8_t *to = sheet + (y * SHEET_SIDE + x) * 4;
    for (int i = 0; to[3] && i < 3; i++) to[i] = (uint8_t)(to[i] * 255 / to[3] > 255 ? 255 : to[i] * 255 / to[3]);
  }
}

int boost_bar_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height) {
  int which = -1;
  for (int i = 0; i < PICTURES && which < 0; i++)
    if (format == kinds[i].format && *width == (uint32_t)kinds[i].side && *height == (uint32_t)kinds[i].side) which = -2;
  if (which == -1) return 0;
  uint64_t hash = 1469598103934665603ull;
  for (uint32_t i = 0; i < bytes; i++) hash = (hash ^ source[i]) * 1099511628211ull;
  which = -1;
  for (int i = 0; i < PICTURES; i++) if (image_hash[i] == hash && format == kinds[i].format) which = i;
  if (which < 0) return 0;
  pthread_mutex_lock(&lock);
  image_at[which] = address & 0x3fffffff;
  if (which == PICTURE_LINE) atomic_store_explicit(&line_at_address, image_at[which], memory_order_relaxed);
  int on = told, steps = filled, look = shape, his = gold;
  const float run = runs, beating = beat, boost = force;
  pthread_mutex_unlock(&lock);
  if (!on) return 0;
  if (which == PICTURE_CELLS || which == PICTURE_TEMPLE_CELLS) {
    memset(clear, 0, sizeof clear);
    *rgba = clear, *width = *height = 4;
  } else if (which == PICTURE_SLOTS || which == PICTURE_TEMPLE_SLOTS) {
    // The game's own pixels, decoded: only the dividers' piece goes.
    for (int y = SLOTS_TOP; y < SLOTS_BOTTOM; y++) memset(*rgba + (y * kinds[which].side + SLOTS_LEFT) * 4, 0, (SLOTS_RIGHT - SLOTS_LEFT) * 4);
    if (his && which == PICTURE_SLOTS) paint_sheet(*rgba), *rgba = sheet, *width = *height = SHEET_SIDE;
  } else {
    if (his) paint_gold(run, beating, boost);
    else paint_bar(steps, look);
    *rgba = bar, *width = BAR_WIDE, *height = BAR_HIGH;
  }
  return 1;
}

void boost_bar_shape(float *first, size_t stride, int count, int matrix, uint32_t texture) {
  if (count != 4 || (texture & 0x3fffffff) != atomic_load_explicit(&line_at_address, memory_order_relaxed)) return;
  pthread_mutex_lock(&lock);
  int line = told && image_at[PICTURE_LINE] && image_at[PICTURE_LINE] == (texture & 0x3fffffff);
  pthread_mutex_unlock(&lock);
  if (!line) return;
  float *at[4];
  for (int i = 0; i < 4; i++) at[i] = (float *)((char *)first + i * stride);
  float left = at[0][0], right = left, top = at[0][1], bottom = top;
  for (int i = 1; i < 4; i++) {
    float x = at[i][0], y = at[i][1];
    left = x < left ? x : left, right = x > right ? x : right, top = y < top ? y : top, bottom = y > bottom ? y : bottom;
  }
  for (int i = 0; i < 4; i++) {
    int low = at[i][1] > (top + bottom) / 2, end = at[i][0] > (left + right) / 2;
    at[i][0] += corner_x[low][end];
    at[i][1] += low ? bottom_down : top_down;
    memcpy(line_at[low * 2 + end], at[i], sizeof line_at[0]);
  }
  line_seen = 1, line_matrix = matrix;
}

static const uint64_t OPENING_NS = 150000000ull;  // A few frames without it, and it has ended.
static uint64_t opened;
void boss_opening(void) { opened = host_nanoseconds(); }
int boss_opening_on(void) { return opened && host_nanoseconds() - opened < OPENING_NS; }
