// Things of the port's own drawn in the game's scene (gx.h): the trail of modern Sonic's kick,
// the glow of the ring counter and the blur of his boost.
//
// The game's thread hands over the triangles, as the camera sees them, and leaves a mark in the
// command stream: a write to a register the chip doesn't have. The commands thread comes to it
// amid the same frame's commands, so what is drawn never runs ahead of the picture. Lights are
// added over what is there, so they wait for the whole scene to be drawn: until the picture is
// copied, which this game does for its glows, or drawn on without perspective. The camera's lens
// is the one of the draws in between, those as wide as the picture: a reflection is smaller.
// Pictures from GX_EXTRA_OVER on wait longer, for the frame to be finished with its counters on.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>

#include "gx_backend.h"
#include "hardware.h"

enum { PICTURES = GX_EXTRA_SIGN + 1, KEPT = 32, COMMAND_BP = 0x61, MARK = 0x7e, XF_PROJECTION = 0x1020, XF_VIEWPORT = 0x101a, BLUR = -1, SHARP = -2, KIND = 6, LENS_WORDS = 13,
       BP_SCISSOR_FIRST = 0x20, BP_SCISSOR_OFFSET = 0x59 };
typedef struct { uint32_t serial; int picture, count, room; Vertex *vertices; GxCameraBlur blur; float balls[GX_KEPT_SHARP][4]; } Lights;
typedef struct { int width, height, fresh; uint8_t *rgba; GxTexture *texture; } Picture;

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static Lights kept[KEPT];
static Picture pictures[PICTURES];
static float last_lens[2];
static uint32_t serials;  // Handed over so far.
// The commands thread's: the marks read and not drawn yet, and the lens they are seen through.
static uint32_t read_marks[KEPT];
int gx_extra_waiting;
static int lens_known;
static uint32_t lens[LENS_WORDS], scissor[3];  // The viewport's six words, then the projection's seven.

void gx_extra_picture(int number, int width, int height, const uint8_t *rgba) {
  uint8_t *copy = malloc((size_t)width * (size_t)height * 4);
  memcpy(copy, rgba, (size_t)width * (size_t)height * 4);
  pthread_mutex_lock(&lock);
  free(pictures[number].rgba);
  pictures[number] = (Picture){width, height, 1, copy, pictures[number].texture};  // It may take the place of another.
  pthread_mutex_unlock(&lock);
}

static void hand_over(int picture, const Vertex *vertices, int count, const GxCameraBlur *blur, const float (*balls)[4]) {
  pthread_mutex_lock(&lock);
  uint32_t serial = ++serials & 0xffffff;
  Lights *lights = &kept[serial % KEPT];
  if (vertices && lights->room < count) {
    free(lights->vertices);
    lights->vertices = malloc((size_t)count * sizeof *vertices);
    lights->room = count;
  }
  if (blur) lights->blur = *blur;
  if (balls && count) memcpy(lights->balls, balls, (size_t)count * sizeof *balls);
  if (vertices && count) memcpy(lights->vertices, vertices, (size_t)count * sizeof *vertices);
  lights->serial = serial, lights->picture = picture, lights->count = count;
  pthread_mutex_unlock(&lock);
  graphics_pipe_write(COMMAND_BP, 1);
  graphics_pipe_write((uint32_t)MARK << 24 | serial, 4);
}

void gx_extra_draw(int picture, const Vertex *vertices, int count) {
  if (count <= MAX_VERTICES) hand_over(picture, vertices, count, 0, 0);
}
void gx_extra_blur(const GxCameraBlur *blur) { hand_over(BLUR, 0, 0, blur, 0); }
void gx_extra_keep_sharp(const float (*balls)[4], int count) { hand_over(SHARP, 0, count < GX_KEPT_SHARP ? count : GX_KEPT_SHARP, 0, balls); }

void gx_extra_reached(uint32_t which) {
  if (gx_extra_waiting == KEPT) gx_extra_waiting = 0;  // Frames with no scene: what is left of them isn't seen.
  if (!gx_extra_waiting) lens_known = 0;
  read_marks[gx_extra_waiting++] = which;
}

int gx_extra_lens(float *out) {
  pthread_mutex_lock(&lock);
  memcpy(out, last_lens, sizeof last_lens);
  pthread_mutex_unlock(&lock);
  return out[0] > 0 && out[1] > 0;
}

static void keep_lens(void) {
  memcpy(lens, &gx.xf[XF_VIEWPORT], sizeof lens);
  memcpy(scissor, &gx.bp[BP_SCISSOR_FIRST], 2 * sizeof *scissor);
  scissor[2] = gx.bp[BP_SCISSOR_OFFSET];
}

// ---- The light around Super Sonic. Where the side of him that is seen meets the one that isn't is his outline: from each
// edge of it a strip goes outwards, bright beside him and fading away. The strips are where that edge is in the scene, so he
// and what is nearer hide them. They are worked out from the very triangles the game draws him with.
enum { OUTLINE_MARK = -1, CORNERS_MOST = 12288, POINTS_MOST = 8192, PLACES = 1 << 14, EDGES = 1 << 15, FACES_US = 1, FACES_AWAY = 2, AT_ONCE = 1020, BP_TEXTURE_ADDRESS = 0x94, XF_NORMALS = 0x400, FADE = 64 };
static const float OUTLINE_WIDE = 0.075f;
static _Atomic uint32_t outlined[GX_OUTLINED];
static _Atomic float outline_strong;
_Atomic int gx_outline_on;
typedef struct { float at[3], out[3]; } OutlinePoint;
typedef struct { uint32_t used, sides; int a, b; } OutlineEdge;
static OutlinePoint points[POINTS_MOST];
static int point_count, corner_count, corners[CORNERS_MOST], places[PLACES];
static OutlineEdge edges[EDGES];
static uint32_t outline_time;

void gx_outline_pictures(const uint32_t *addresses, int count, float strong) {
  for (int i = 0; i < GX_OUTLINED; i++) atomic_store_explicit(&outlined[i], i < count ? addresses[i] & 0x3fffffff : 0, memory_order_relaxed);
  atomic_store_explicit(&outline_strong, strong, memory_order_relaxed);
  atomic_store(&gx_outline_on, count && strong > 0);
}
// The same place is one point, with what all that is drawn there says is outwards.
static int outline_point(const Vertex *v) {
  const float *m = (const float *)&gx.xf[(v->matrix[VERTEX_MATRIX_POSITION] & 63) * 4], *n = (const float *)&gx.xf[XF_NORMALS + (v->matrix[VERTEX_MATRIX_POSITION] & 31) * 3];
  OutlinePoint p;
  for (int i = 0; i < 3; i++) {
    p.at[i] = m[i * 4] * v->position[0] + m[i * 4 + 1] * v->position[1] + m[i * 4 + 2] * v->position[2] + m[i * 4 + 3];
    p.out[i] = n[i * 3] * v->normal[0] + n[i * 3 + 1] * v->normal[1] + n[i * 3 + 2] * v->normal[2];
  }
  const float size = sqrtf(p.out[0] * p.out[0] + p.out[1] * p.out[1] + p.out[2] * p.out[2]);
  for (int i = 0; i < 3; i++) p.out[i] = size > 0 ? p.out[i] / size : 0;
  const int cell[3] = {(int)lrintf(p.at[0] * 4096), (int)lrintf(p.at[1] * 4096), (int)lrintf(p.at[2] * 4096)};
  uint32_t slot = ((uint32_t)cell[0] * 73856093u ^ (uint32_t)cell[1] * 19349663u ^ (uint32_t)cell[2] * 83492791u) & (PLACES - 1);
  for (; places[slot]; slot = (slot + 1) & (PLACES - 1)) {
    OutlinePoint *same = &points[places[slot] - 1];
    if (fabsf(same->at[0] - p.at[0]) + fabsf(same->at[1] - p.at[1]) + fabsf(same->at[2] - p.at[2]) > 0.0004f) continue;
    for (int i = 0; i < 3; i++) same->out[i] += p.out[i];
    return places[slot] - 1;
  }
  if (point_count == POINTS_MOST) return -1;
  points[point_count++] = p;
  places[slot] = point_count;
  return point_count - 1;
}
void gx_outline_note(int primitive, const Vertex *vertices, int count) {
  static int at[MAX_VERTICES];
  float half_width;
  memcpy(&half_width, &gx.xf[XF_VIEWPORT], sizeof half_width);
  if (gx.xf[XF_PROJECTION + KIND] || half_width < EFB_WIDTH / 2 || !gx_vertex_normals(gx_vertex_format)) return;
  const uint32_t picture = (gx.bp[BP_TEXTURE_ADDRESS] & 0xffffff) << 5;
  int his = 0;
  for (int i = 0; i < GX_OUTLINED && !his; i++) his = picture && picture == atomic_load_explicit(&outlined[i], memory_order_relaxed);
  if (!his) return;
  if (!corner_count) gx_extra_reached((uint32_t)OUTLINE_MARK);
  keep_lens(), lens_known = 1;
  for (int i = 0; i < count; i++) at[i] = outline_point(&vertices[i]);
  const int quads = primitive == PRIM_QUADS || primitive == PRIM_QUADS2, step = primitive == PRIM_TRIANGLES ? 3 : quads ? 4 : 1;
  for (int i = 0; i + (quads ? 3 : 2) < count; i += step) for (int half = 0; half < (quads ? 2 : 1); half++) {
    int a = i, b = i + 1, c = i + 2;
    if (quads && half) b = i + 2, c = i + 3;
    if (primitive == PRIM_FAN) a = 0, b = i + 1, c = i + 2;
    if (primitive == PRIM_STRIP && i & 1) a = i + 1, b = i;
    if (at[a] < 0 || at[b] < 0 || at[c] < 0 || at[a] == at[b] || at[b] == at[c] || at[a] == at[c] || corner_count + 3 > CORNERS_MOST) continue;
    corners[corner_count++] = at[a], corners[corner_count++] = at[b], corners[corner_count++] = at[c];
  }
}
static void outline_edge(int a, int b, uint32_t side, uint32_t used) {
  if (a > b) { const int was = a; a = b, b = was; }
  uint32_t slot = ((uint32_t)a * 73856093u ^ (uint32_t)b * 19349663u) & (EDGES - 1);
  for (int tries = 0; tries < 64; tries++, slot = (slot + 1) & (EDGES - 1)) {
    OutlineEdge *e = &edges[slot];
    if (e->used != used) *e = (OutlineEdge){used, 0, a, b};
    if (e->a != a || e->b != b) continue;
    e->sides |= side;
    return;
  }
}
// Where he is on the screen, in squares. The light is only around him: none of it falls on his own face or body.
enum { SHAPE = 320, SHAPE_EDGE = 24, SHAPE_STEPS = 10 };
static uint8_t shape[SHAPE][SHAPE];
static float shape_left, shape_top, shape_scale;
static int shape_place(const float *at, float *x, float *y) {
  if (at[2] > -0.05f) return 0;
  *x = (at[0] / -at[2] - shape_left) * shape_scale + SHAPE_EDGE, *y = (at[1] / -at[2] - shape_top) * shape_scale + SHAPE_EDGE;
  return 1;
}
static void shape_draw(void) {
  float right = -1e9f, bottom = -1e9f;
  shape_left = shape_top = 1e9f;
  for (int i = 0; i < point_count; i++) {
    const float *at = points[i].at;
    if (at[2] > -0.05f) continue;
    const float x = at[0] / -at[2], y = at[1] / -at[2];
    shape_left = fminf(shape_left, x), right = fmaxf(right, x), shape_top = fminf(shape_top, y), bottom = fmaxf(bottom, y);
  }
  shape_scale = (SHAPE - 2 * SHAPE_EDGE) / fmaxf(1e-4f, fmaxf(right - shape_left, bottom - shape_top));
  memset(shape, 0, sizeof shape);
  for (int i = 0; i + 2 < corner_count; i += 3) {
    float x[3], y[3];
    if (!shape_place(points[corners[i]].at, &x[0], &y[0]) || !shape_place(points[corners[i + 1]].at, &x[1], &y[1]) || !shape_place(points[corners[i + 2]].at, &x[2], &y[2])) continue;
    const int from = (int)fmaxf(0, ceilf(fminf(y[0], fminf(y[1], y[2])) - 0.5f)), to = (int)fminf(SHAPE - 1, floorf(fmaxf(y[0], fmaxf(y[1], y[2])) - 0.5f));
    for (int row = from; row <= to; row++) {
      const float middle = (float)row + 0.5f;
      float first = 1e9f, last = -1e9f;
      for (int k = 0; k < 3; k++) {
        const int n = (k + 1) % 3;
        if ((y[k] <= middle) == (y[n] <= middle)) continue;
        const float cross = x[k] + (x[n] - x[k]) * (middle - y[k]) / (y[n] - y[k]);
        first = fminf(first, cross), last = fmaxf(last, cross);
      }
      const int begin = (int)fmaxf(0, ceilf(first - 0.5f)), end = (int)fminf(SHAPE - 1, floorf(last - 0.5f));
      if (end >= begin) memset(&shape[row][begin], 1, (size_t)(end - begin + 1));
    }
  }
}
// How much of the way out from a point of his outline is clear of him, from 0 to 1.
static float shape_clear(const float *from, const float *to) {
  float x0, y0, x1, y1;
  if (!shape_place(from, &x0, &y0) || !shape_place(to, &x1, &y1)) return 0;
  const float long_ = sqrtf((x1 - x0) * (x1 - x0) + (y1 - y0) * (y1 - y0)), skip = long_ > 0 ? fminf(0.5f, 2.2f / long_) : 1;
  for (int i = 0; i <= SHAPE_STEPS; i++) {
    const float t = skip + (1 - skip) * (float)i / SHAPE_STEPS;
    const int x = (int)(x0 + (x1 - x0) * t), y = (int)(y0 + (y1 - y0) * t);
    if (x >= 0 && y >= 0 && x < SHAPE && y < SHAPE && shape[y][x]) return i ? t - (1 - skip) / SHAPE_STEPS : 0;
  }
  return 1;
}
static GxTexture *outline_fade(void) {
  static GxTexture *texture;
  if (texture) return texture;
  static uint8_t rgba[4 * FADE * 4];
  for (int y = 0; y < FADE; y++) for (int x = 0; x < 4; x++) {
    const float t = ((float)y + 0.5f) / FADE, left = 1 - t, line = expf(-(t / 0.16f) * (t / 0.16f)), haze = 0.62f * left * left * (1 - 0.35f * t);
    const float gold[3] = {1, 0.80f, 0.16f}, bright[3] = {1, 0.98f, 0.72f};
    uint8_t *to = rgba + (y * 4 + x) * 4;
    const float all = fminf(1, line + haze);
    for (int i = 0; i < 3; i++) to[i] = (uint8_t)(255 * fminf(1, bright[i] * line + gold[i] * haze));
    to[3] = (uint8_t)(255 * all * 0.7f);  // Less than its light: it shines on what is behind.
  }
  texture = gx_backend->texture_create();
  gx_backend->texture_upload(texture, 4, FADE, 1, rgba);
  return texture;
}
// With the scene's lens in place.
static void outline_show(void) {
  static Vertex strips[AT_ONCE];
  static uint32_t used;
  const float strong = atomic_load_explicit(&outline_strong, memory_order_relaxed), seconds = (float)(outline_time++ % 36000) / 60;
  int count = 0;
  used++;
  shape_draw();
  for (int i = 0; i + 2 < corner_count; i += 3) {
    const float *a = points[corners[i]].at, *b = points[corners[i + 1]].at, *c = points[corners[i + 2]].at;
    const float u[3] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, v[3] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
    const float faces = (u[1] * v[2] - u[2] * v[1]) * a[0] + (u[2] * v[0] - u[0] * v[2]) * a[1] + (u[0] * v[1] - u[1] * v[0]) * a[2];
    for (int k = 0; k < 3; k++) outline_edge(corners[i + k], corners[i + (k + 1) % 3], faces > 0 ? FACES_US : FACES_AWAY, used);
  }
  for (int i = 0; i < EDGES; i++) {
    const OutlineEdge *e = &edges[i];
    if (e->used != used || e->sides != (FACES_US | FACES_AWAY)) continue;
    float from[2][3], to[2][3], clear[2];
    int good = 1;
    for (int k = 0; k < 2; k++) {
      const OutlinePoint *p = &points[k ? e->b : e->a];
      const float far = sqrtf(p->at[0] * p->at[0] + p->at[1] * p->at[1] + p->at[2] * p->at[2]);
      float along = 0, size = 0, out[3];
      if (far < 0.05f) { good = 0; break; }
      for (int j = 0; j < 3; j++) along += p->out[j] * p->at[j] / far;
      for (int j = 0; j < 3; j++) out[j] = p->out[j] - along * p->at[j] / far, size += out[j] * out[j];
      if (size < 1e-6f) { good = 0; break; }
      // It flickers a little, in waves that go along him.
      const float wide = OUTLINE_WIDE * (1 + 0.14f * sinf(seconds * 9 + p->at[1] * 11) + 0.1f * sinf(seconds * 23 + p->at[0] * 17)) / sqrtf(size);
      for (int j = 0; j < 3; j++) from[k][j] = p->at[j], to[k][j] = p->at[j] + out[j] * wide;
      clear[k] = shape_clear(from[k], to[k]);
      for (int j = 0; j < 3; j++) to[k][j] = p->at[j] + out[j] * wide * clear[k];
    }
    if (!good || clear[0] + clear[1] <= 0) continue;
    static const int order[6][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
    for (int k = 0; k < 6; k++) {
      Vertex *v = &strips[count++];
      memset(v, 0, sizeof *v);
      memcpy(v->position, order[k][1] ? to[order[k][0]] : from[order[k][0]], sizeof v->position);
      v->uv[0][0] = 0.5f, v->uv[0][1] = order[k][1] ? 1 - 0.5f / FADE : 0.5f / FADE;
      for (int j = 0; j < 4; j++) v->color[0][j] = strong * fminf(1, clear[order[k][0]] * 2.5f);
    }
    if (count == AT_ONCE) gx_draw_lights(outline_fade(), strips, count, GX_LAID_AMONG), count = 0;
  }
  if (count) gx_draw_lights(outline_fade(), strips, count, GX_LAID_AMONG);
}
static void outline_forget(void) {
  if (point_count) memset(places, 0, sizeof places);
  point_count = corner_count = 0;
}

void gx_extra_show(int before) {
  // A draw through the scene's own lens: kept for later.
  float half_width;
  memcpy(&half_width, &gx.xf[XF_VIEWPORT], sizeof half_width);
  if (before == GX_EXTRA_DRAW && !gx.xf[XF_PROJECTION + KIND]) {
    if (half_width < EFB_WIDTH / 2) return;
    const int known = lens_known;
    keep_lens();
    if (!known) {
      pthread_mutex_lock(&lock);
      memcpy(&last_lens[0], &lens[KIND], sizeof *last_lens), memcpy(&last_lens[1], &lens[KIND + 2], sizeof *last_lens);
      pthread_mutex_unlock(&lock);
    }
    lens_known = 1;
    return;
  }
  if (!lens_known) { outline_forget(); return; }  // Nothing of the scene is drawn yet.
  int waiting = gx_extra_waiting;
  gx_extra_waiting = 0;
  uint32_t lens_was[LENS_WORDS], scissor_was[3] = {gx.bp[BP_SCISSOR_FIRST], gx.bp[BP_SCISSOR_FIRST + 1], gx.bp[BP_SCISSOR_OFFSET]};
  memcpy(lens_was, &gx.xf[XF_VIEWPORT], sizeof lens);
  memcpy(&gx.xf[XF_VIEWPORT], lens, sizeof lens);
  gx.bp[BP_SCISSOR_FIRST] = scissor[0], gx.bp[BP_SCISSOR_FIRST + 1] = scissor[1], gx.bp[BP_SCISSOR_OFFSET] = scissor[2];
  pthread_mutex_lock(&lock);
  const Lights *sharp = 0;
  for (int i = 0; i < waiting; i++) {
    const Lights *one = &kept[read_marks[i] % KEPT];
    if (one->serial == read_marks[i] && one->picture == SHARP) sharp = one;
  }
  for (int i = 0; i < waiting; i++) {
    Lights *lights = &kept[read_marks[i] % KEPT];
    if (lights->serial != read_marks[i]) continue;  // From before a saved state was loaded.
    if (lights->picture == BLUR && before != GX_EXTRA_SCREEN) gx_camera_blur_draw(&lights->blur, sharp ? sharp->balls : 0, sharp ? sharp->count : 0);  // Not over the counters.
    if (!lights->count || lights->picture < 0) continue;
    if (lights->picture >= GX_EXTRA_OVER && before != GX_EXTRA_SCREEN) {
      read_marks[gx_extra_waiting++] = read_marks[i];
      continue;
    }
    Picture *picture = &pictures[lights->picture];
    if (picture->fresh) {
      picture->fresh = 0;
      if (!picture->texture) picture->texture = gx_backend->texture_create();
      gx_backend->texture_upload(picture->texture, (uint32_t)picture->width, (uint32_t)picture->height, 1, picture->rgba);
    }
    if (picture->texture) gx_draw_lights(picture->texture, lights->vertices, lights->count, lights->picture == GX_EXTRA_GEMS ? GX_LAID_IN : lights->picture == GX_EXTRA_SIGN ? GX_LAID_OVER : lights->picture >= GX_EXTRA_OVER);
  }
  pthread_mutex_unlock(&lock);
  if (corner_count && before != GX_EXTRA_SCREEN) outline_show();
  outline_forget();
  memcpy(&gx.xf[XF_VIEWPORT], lens_was, sizeof lens);
  gx.bp[BP_SCISSOR_FIRST] = scissor_was[0], gx.bp[BP_SCISSOR_FIRST + 1] = scissor_was[1], gx.bp[BP_SCISSOR_OFFSET] = scissor_was[2];
}
