// Pictures between the game's own, for a screen faster than the game. The game works out
// at most 60 frames a second, and its speed is tied to that. So each frame's drawing is
// noted as it goes to the backend, and once the frame is done it's drawn again, once or more,
// with everything part of the way from where it was in the frame before to where it is now, as
// far as each picture's moment is between the two (gx_vulkan.c).
//
// Part of the way means each draw's matrices, projection and vertices, mixed with those of the
// same draw a frame ago. Draws have no names, so they're known by what they draw with: the
// shader, the picture on it, how many vertices, and where on the picture some of those
// are. Several can share all that, such as a row of rings. The camera's own movement is
// worked out from draws there is only one of, and tells which of the last frame's rings
// each one is: the one nearest where the camera's movement puts it. A draw with no match
// is taken to stand still in the world, so only the camera moves it. A flat one, such as a
// digit of the score, is only matched with one near where it is.
//
// Nothing the game can read changes: copies of the picture go to textures of their own
// while it's drawn, and the backend is left holding what the game last set. When the
// camera jumps to another place there is nothing between, and that frame is shown alone.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "gx.h"
#include "gx_between.h"

enum {
  ROWS = 64, ROW_FLOATS = 4, MATRIX_FLOATS = 12, PERSPECTIVE_AT = 14, PROJECTION_FLOATS = 16, BLENDED_DRAW_FLOATS = 32,
  KEY_SLOTS = 4096, MOST_TWINS = 256, MOST_SAMPLES = 48, MOST_ALIKE = 256, WHOLE_WIDTH = 640, VISIBLE_LINES = 448,
};
enum { EVENT_SHADER, EVENT_STATE, EVENT_VIEWPORT, EVENT_SCISSOR, EVENT_BIND, EVENT_CONSTANTS, EVENT_DRAW, EVENT_CLEAR, EVENT_COPY_COLOR, EVENT_COPY_DEPTH };

typedef struct { GxTexture *texture; GxSampling sampling; } Bound;
typedef struct { uint32_t at, bytes; } Block;

typedef struct {
  int primitive, count;
  uint32_t vertices, key;
  uint64_t rows;  // Which rows start a matrix that places its vertices.
  Block blocks[CONSTANTS_BLOCKS];
  int32_t next_alike, partner;  // In the frame before: the next with the same key; here: the draw it's the same as, or -1.
  uint8_t aside, taken, perspective;
} Draw;

typedef struct {
  uint8_t kind, aside, smooth, map;
  union {
    GxShader shader;
    GxRenderState state;
    GxViewport viewport;
    GxRectangle scissor;
    Bound bound;
    struct { int block; Block data; } constants;
    uint32_t draw;
    GxClear clear;
    struct { GxTexture *to; GxRectangle from; int width, height; GxChannels channels; } copy;
  };
} Event;

typedef struct {
  GxShader shader;
  GxRenderState state;
  GxViewport viewport;
  GxRectangle scissor;
  Bound bound[MAX_TEXTURE_MAPS];
  Block blocks[CONSTANTS_BLOCKS];
} Holding;

typedef struct {
  Event *events;
  Draw *draws;
  uint8_t *data;
  uint32_t event_count, event_room, draw_count, draw_room;
  size_t data_count, data_room;
  Holding first;  // What the backend held as the frame began.
  int whole;      // Noted from its first command to its last.
} Log;

int gx_between_on, gx_between_replaying, gx_between_aside;
static float part = 0.5f;  // How far from the frame before to this one.
static float between(float from, float to) { return from + (to - from) * part; }
static const GxBackend *under;
static GxBackend over;
static Log logs[2], *now = &logs[0], *before = &logs[1];
static Holding holding;
static int noting;

static void *grown(void *memory, size_t *room, size_t wanted, size_t each) {
  if (wanted <= *room) return memory;
  size_t larger = *room ? *room * 2 : 1024;
  while (larger < wanted) larger *= 2;
  memory = realloc(memory, larger * each);
  if (!memory) { fprintf(stderr, "stop: no memory left for the pictures in between\n"); exit(10); }
  *room = larger;
  return memory;
}

static uint32_t keep(const void *data, size_t bytes) {
  size_t at = (now->data_count + 15) & ~(size_t)15;
  now->data = grown(now->data, &now->data_room, at + bytes, 1);
  memcpy(now->data + at, data, bytes);
  now->data_count = at + bytes;
  return (uint32_t)at;
}

static Event *note(int kind) {
  size_t room = now->event_room;
  now->events = grown(now->events, &room, now->event_count + 1u, sizeof *now->events);
  now->event_room = (uint32_t)room;
  Event *event = &now->events[now->event_count++];
  memset(event, 0, sizeof *event);
  event->kind = (uint8_t)kind;
  return event;
}

static void shader_use(GxShader shader) {
  holding.shader = shader;
  if (noting) note(EVENT_SHADER)->shader = shader;
  under->shader_use(shader);
}

static void constants_send(int block, const void *data, size_t bytes) {
  if (noting) {
    Block kept = {keep(data, bytes), (uint32_t)bytes};
    Event *event = note(EVENT_CONSTANTS);
    event->constants.block = block;
    event->constants.data = holding.blocks[block] = kept;
  }
  under->constants_send(block, data, bytes);
}

static void render_state(const GxRenderState *state) {
  holding.state = *state;
  if (noting) note(EVENT_STATE)->state = *state;
  under->render_state(state);
}

static void viewport(const GxViewport *v) {
  holding.viewport = *v;
  if (noting) note(EVENT_VIEWPORT)->viewport = *v;
  under->viewport(v);
}

static void scissor(const GxRectangle *area) {
  holding.scissor = *area;
  if (noting) note(EVENT_SCISSOR)->scissor = *area;
  under->scissor(area);
}

static void texture_bind(int map, GxTexture *texture, const GxSampling *sampling) {
  Bound bound = {texture, *sampling};
  holding.bound[map] = bound;
  if (noting) {
    Event *event = note(EVENT_BIND);
    event->map = (uint8_t)map;
    event->bound = bound;
  }
  under->texture_bind(map, texture, sampling);
}

static uint32_t vertices_kept;
static uint64_t vertices_rows;

static void vertices_send(const void *vertices, int count) {
  if (noting) {
    const Vertex *v = vertices;
    vertices_kept = keep(vertices, (size_t)count * sizeof(Vertex));
    vertices_rows = 0;
    for (int i = 0; i < count; i++) vertices_rows |= 1ull << (v[i].matrix[VERTEX_MATRIX_POSITION] & (ROWS - 1));
  }
  under->vertices_send(vertices, count);
}

static uint32_t mixed(uint32_t hash, const void *data, size_t bytes) {
  const uint8_t *from = data;
  for (size_t i = 0; i < bytes; i++) hash = (hash ^ from[i]) * 16777619u;
  return hash;
}

static void draw(int primitive, int count) {
  gx_between_aside = 0;
  under->draw(primitive, count);
  if (!noting || !count) return;
  size_t room = now->draw_room;
  now->draws = grown(now->draws, &room, now->draw_count + 1u, sizeof *now->draws);
  now->draw_room = (uint32_t)room;
  Draw *d = &now->draws[now->draw_count];
  memset(d, 0, sizeof *d);
  d->primitive = primitive, d->count = count, d->vertices = vertices_kept, d->rows = vertices_rows, d->aside = (uint8_t)gx_between_aside;
  d->partner = -1;
  memcpy(d->blocks, holding.blocks, sizeof d->blocks);
  const Vertex *v = (const Vertex *)(now->data + d->vertices);
  uint32_t key = mixed(2166136261u, &holding.shader, sizeof holding.shader);
  key = mixed(key, &primitive, sizeof primitive);
  key = mixed(key, &count, sizeof count);
  key = mixed(key, &holding.bound[0].texture, sizeof holding.bound[0].texture);
  int some[3] = {0, count / 2, count - 1};
  for (int i = 0; i < 3; i++) key = mixed(key, v[some[i]].uv[0], sizeof v->uv[0]);
  d->key = key;
  if (d->blocks[CONSTANTS_DRAW].bytes) d->perspective = ((const float *)(now->data + d->blocks[CONSTANTS_DRAW].at))[PERSPECTIVE_AT] != 0;
  note(EVENT_DRAW)->draw = now->draw_count++;
}

static void clear(const GxClear *c) {
  if (noting) note(EVENT_CLEAR)->clear = *c;
  under->clear(c);
}

static void note_copy(int kind, GxTexture *to, const GxRectangle *from, int width, int height, GxChannels channels, int smooth) {
  if (!noting) return;
  Event *event = note(kind);
  event->aside = (uint8_t)gx_between_aside, event->smooth = (uint8_t)smooth;
  event->copy.to = to, event->copy.from = *from, event->copy.width = width, event->copy.height = height, event->copy.channels = channels;
}

static void copy_color(GxTexture *to, const GxRectangle *from, int width, int height, GxChannels channels, int smooth) {
  gx_between_aside = 0;
  under->copy_color(to, from, width, height, channels, smooth);
  note_copy(EVENT_COPY_COLOR, to, from, width, height, channels, smooth);
}

static void copy_depth(GxTexture *to, const GxRectangle *from, int width, int height) {
  gx_between_aside = 0;
  under->copy_depth(to, from, width, height);
  note_copy(EVENT_COPY_DEPTH, to, from, width, height, (GxChannels){0}, 0);
}

static void begin(void) {
  noting = 1;
  now->event_count = now->draw_count = 0;
  now->data_count = 0;
  now->whole = 0;
}

static void present(const GxRectangle *from) {
  if (noting) now->whole = 1;
  under->present(from);
  if (!gx_between_on) {
    if (noting) noting = 0, logs[0].whole = logs[1].whole = 0;
    return;
  }
  if (!noting) {
    // What the backend holds was sent before anything was noted, so all of it is sent again.
    gx_settings_written++;
    for (int i = 0; i < XF_PARTS; i++) gx_xf_written[i]++;
    memset(holding.blocks, 0, sizeof holding.blocks);
    begin();
    now->first = holding;
    return;
  }
  Log *old = before;
  before = now, now = old;
  begin();
  // The blocks carry over, as the game only sends what it changed.
  for (int i = 0; i < CONSTANTS_BLOCKS; i++) {
    if (holding.blocks[i].bytes) holding.blocks[i].at = keep(before->data + holding.blocks[i].at, holding.blocks[i].bytes);
  }
  now->first = holding;
}

const GxBackend *gx_between_wrap(const GxBackend *backend) {
  under = backend;
  over = *backend;
  over.shader_use = shader_use, over.constants_send = constants_send, over.render_state = render_state;
  over.viewport = viewport, over.scissor = scissor, over.texture_bind = texture_bind;
  over.vertices_send = vertices_send, over.draw = draw, over.clear = clear;
  over.copy_color = copy_color, over.copy_depth = copy_depth, over.present = present;
  return &over;
}

// Matching this frame's draws with the last one's. Matrices are 3 rows of 4, from a
// model's own space to the camera's, and a movement of the camera is one more of them.
static const float *block_floats(const Log *log, const Draw *d, int block) { return (const float *)(log->data + d->blocks[block].at); }

static const float *placing(const Log *log, const Draw *d) {
  int row = __builtin_ctzll(d->rows);
  if (row > ROWS - 3 || d->blocks[CONSTANTS_MATRICES].bytes < ROWS * ROW_FLOATS * sizeof(float)) return 0;
  return block_floats(log, d, CONSTANTS_MATRICES) + row * ROW_FLOATS;
}

static void multiply(float out[MATRIX_FLOATS], const float *a, const float *b) {
  float made[MATRIX_FLOATS];
  for (int r = 0; r < 3; r++) {
    for (int c = 0; c < 4; c++) made[r * 4 + c] = a[r * 4] * b[c] + a[r * 4 + 1] * b[4 + c] + a[r * 4 + 2] * b[8 + c] + (c == 3 ? a[r * 4 + 3] : 0);
  }
  memcpy(out, made, sizeof made);
}

static int invert(float out[MATRIX_FLOATS], const float *m) {
  float a = m[5] * m[10] - m[6] * m[9], b = m[6] * m[8] - m[4] * m[10], c = m[4] * m[9] - m[5] * m[8];
  float whole = m[0] * a + m[1] * b + m[2] * c;
  if (!(fabsf(whole) > 1e-12f)) return 0;
  float made[MATRIX_FLOATS] = {a, m[2] * m[9] - m[1] * m[10], m[1] * m[6] - m[2] * m[5], 0, b, m[0] * m[10] - m[2] * m[8], m[2] * m[4] - m[0] * m[6], 0,
                               c, m[1] * m[8] - m[0] * m[9], m[0] * m[5] - m[1] * m[4], 0};
  for (int r = 0; r < 3; r++) {
    for (int k = 0; k < 3; k++) made[r * 4 + k] /= whole;
    made[r * 4 + 3] = -(made[r * 4] * m[3] + made[r * 4 + 1] * m[7] + made[r * 4 + 2] * m[11]);
  }
  memcpy(out, made, sizeof made);
  return 1;
}

static float distance(const float *a, const float *b) {
  float x = a[3] - b[3], y = a[7] - b[7], z = a[11] - b[11];
  return sqrtf(x * x + y * y + z * z);
}

static float length(const float *m) { return sqrtf(m[3] * m[3] + m[7] * m[7] + m[11] * m[11]); }

#define NEAR_ENOUGH 0.5f
static int32_t heads[KEY_SLOTS];
static float camera[MATRIX_FLOATS], camera_back[MATRIX_FLOATS];  // From the last frame's view to this one's, and back.
static int camera_known;

static int only_one(const Log *log, uint32_t key, int32_t first) {
  int found = 0;
  for (int32_t i = first; i >= 0; i = log->draws[i].next_alike) found += log->draws[i].key == key;
  return found == 1;
}

// The camera's movement is the one most of the world's draws agree on.
static void find_camera(void) {
  static float sample[MOST_SAMPLES][MATRIX_FLOATS], far_away[MOST_SAMPLES];
  static uint32_t seen[KEY_SLOTS];
  int samples = 0;
  camera_known = 0;
  memset(seen, 0, sizeof seen);
  for (uint32_t i = 0; i < now->draw_count; i++) seen[now->draws[i].key % KEY_SLOTS]++;
  for (uint32_t i = 0; i < now->draw_count && samples < MOST_SAMPLES; i++) {
    const Draw *d = &now->draws[i];
    if (!d->perspective || d->aside || seen[d->key % KEY_SLOTS] != 1) continue;
    int32_t other = heads[d->key % KEY_SLOTS];
    while (other >= 0 && before->draws[other].key != d->key) other = before->draws[other].next_alike;
    if (other < 0 || !only_one(before, d->key, other) || !before->draws[other].perspective) continue;
    const float *to = placing(now, d), *from = placing(before, &before->draws[other]);
    float back[MATRIX_FLOATS];
    if (!to || !from || !invert(back, from)) continue;
    multiply(sample[samples], to, back);
    far_away[samples++] = length(to);
  }
  int best = -1, most = 0;
  for (int i = 0; i < samples; i++) {
    int agree = 0;
    for (int j = 0; j < samples; j++) {
      float apart = 0;
      for (int k = 0; k < MATRIX_FLOATS; k++) if (k % 4 != 3) apart += fabsf(sample[i][k] - sample[j][k]);
      agree += apart < 0.01f && distance(sample[i], sample[j]) < 0.02f * (far_away[j] + 1);
    }
    if (agree > most) most = agree, best = i;
  }
  if (best < 0 || most < 3 || !invert(camera_back, sample[best])) return;
  memcpy(camera, sample[best], sizeof camera);
  camera_known = 1;
}

// The camera is somewhere else altogether: it turned 25 degrees or more at once, or moved
// by half of how far away most things are.
static int camera_jumped(void) {
  if (!camera_known) return 0;
  float turned = (camera[0] + camera[5] + camera[10] - 1) / 2;
  if (turned < 0.906f) return 1;
  float total = 0;
  int counted = 0;
  for (uint32_t i = 0; i < now->draw_count; i++) {
    const float *at = now->draws[i].perspective ? placing(now, &now->draws[i]) : 0;
    if (at) total += length(at), counted++;
  }
  return counted && length(camera) > total / (float)counted / 2;
}

// Where a flat draw, such as a digit of the score, is on the screen: two of its corners.
static int flat_corners(const Log *log, const Draw *d, float at[2][2]) {
  if (d->blocks[CONSTANTS_MATRICES].bytes < ROWS * ROW_FLOATS * sizeof(float)) return 0;
  const float *rows = block_floats(log, d, CONSTANTS_MATRICES);
  const Vertex *v = (const Vertex *)(log->data + d->vertices);
  int which[2] = {0, d->count / 2};
  for (int i = 0; i < 2; i++) {
    int row = v[which[i]].matrix[VERTEX_MATRIX_POSITION];
    if (row > ROWS - 3) return 0;
    const float *m = rows + row * ROW_FLOATS, *p = v[which[i]].position;
    for (int k = 0; k < 2; k++) at[i][k] = m[k * 4] * p[0] + m[k * 4 + 1] * p[1] + m[k * 4 + 2] * p[2] + m[k * 4 + 3];
  }
  return 1;
}

// How far apart two flat draws are, in their own size. The same digit elsewhere in a
// number is another draw: mixed with that one, it would float between the two places.
static float flat_apart(const Draw *d, const Draw *was) {
  float to[2][2], from[2][2], moved = 0;
  if (!flat_corners(now, d, to) || !flat_corners(before, was, from)) return INFINITY;
  for (int i = 0; i < 2; i++) {
    float m = hypotf(to[i][0] - from[i][0], to[i][1] - from[i][1]);
    if (m > moved) moved = m;
  }
  return moved == 0 ? 0 : moved / hypotf(to[1][0] - to[0][0], to[1][1] - to[0][1]);
}

static int match(void) {
  memset(heads, -1, sizeof heads);
  for (int32_t i = (int32_t)before->draw_count - 1; i >= 0; i--) {
    Draw *d = &before->draws[i];
    d->taken = 0;
    d->next_alike = heads[d->key % KEY_SLOTS];
    heads[d->key % KEY_SLOTS] = i;
  }
  find_camera();
  if (camera_jumped()) return 0;
  uint32_t matched = 0;
  for (uint32_t i = 0; i < now->draw_count; i++) {
    Draw *d = &now->draws[i];
    d->partner = -1;
    const float *at = camera_known && d->perspective ? placing(now, d) : 0;
    float nearest = INFINITY;
    int looked = 0;
    for (int32_t other = heads[d->key % KEY_SLOTS]; other >= 0 && looked < MOST_ALIKE; other = before->draws[other].next_alike) {
      Draw *o = &before->draws[other];
      if (o->key != d->key || o->taken || o->count != d->count || o->perspective != d->perspective || o->rows != d->rows) continue;
      if (!d->perspective) {
        float apart = flat_apart(d, o);
        if (apart <= NEAR_ENOUGH && apart < nearest) nearest = apart, d->partner = other;
        looked++;
        if (apart == 0) break;
        continue;
      }
      const float *was = at ? placing(before, o) : 0;
      if (!was) { d->partner = other; break; }  // In the order they came.
      float moved[MATRIX_FLOATS];
      multiply(moved, camera, was);
      float apart = distance(moved, at);
      if (apart < nearest) nearest = apart, d->partner = other;
      looked++;
    }
    if (d->partner >= 0) before->draws[d->partner].taken = 1, matched++;
  }
  return matched * 5 >= now->draw_count * 2;
}

int gx_between_ready(void) {
  static int told;
  if (!noting || !now->whole || !before->whole || !now->draw_count || !before->draw_count) return 0;
  // Drawing over what the last frame left would show both, so the frame has to begin by
  // clearing all that's seen.
  const Event *first = 0;
  for (uint32_t i = 0; i < now->event_count && !first; i++) {
    int kind = now->events[i].kind;
    if (kind == EVENT_CLEAR || kind == EVENT_DRAW || kind == EVENT_COPY_COLOR || kind == EVENT_COPY_DEPTH) first = &now->events[i];
  }
  if (!first || first->kind != EVENT_CLEAR || !first->clear.color_write || !first->clear.depth_write || first->clear.area.x > 0 || first->clear.area.y > 0
      || first->clear.area.width < WHOLE_WIDTH || first->clear.area.height < VISIBLE_LINES) {
    if (!told++) fprintf(stderr, "between: a frame doesn't begin with a clear, so it's shown alone\n");
    return 0;
  }
  return match();
}

// Drawing it.
static struct { GxTexture *of, *own; unsigned made; } twins[MOST_TWINS];
static unsigned replays;

static GxTexture *twin_for(GxTexture *of) {
  uint32_t slot = mixed(2166136261u, &of, sizeof of) % MOST_TWINS;
  for (int tried = 0; tried < MOST_TWINS; tried++, slot = (slot + 1) % MOST_TWINS) {
    if (twins[slot].of && twins[slot].of != of) continue;
    if (!twins[slot].of) twins[slot].of = of, twins[slot].own = under->texture_create();
    twins[slot].made = replays;
    return twins[slot].own;
  }
  static int told;
  if (!told++) fprintf(stderr, "between: more than %d copies in a frame, so some go to the game's own\n", MOST_TWINS);
  return of;
}

static GxTexture *read_from(GxTexture *of) {
  uint32_t slot = mixed(2166136261u, &of, sizeof of) % MOST_TWINS;
  for (int tried = 0; tried < MOST_TWINS && twins[slot].of; tried++, slot = (slot + 1) % MOST_TWINS) {
    if (twins[slot].of == of) return twins[slot].made == replays ? twins[slot].own : of;
  }
  return of;
}

static void bind(int map, const Bound *bound) {
  if (bound->texture) under->texture_bind(map, read_from(bound->texture), &bound->sampling);
}

// Rows of a matrix that moves a texture. One that starts over, going from near 1 back to
// 0, would sweep across the whole picture on the way, so it's left where it is.
static void row_between(float *out, const float *a, const float *b) {
  int started_over = fabsf(a[3] - b[3]) > 0.5f && fabsf(a[0] - b[0]) + fabsf(a[1] - b[1]) + fabsf(a[2] - b[2]) < 1e-3f;
  for (int i = 0; i < ROW_FLOATS; i++) out[i] = started_over ? b[i] : between(a[i], b[i]);
}

static void send_rows(const Draw *d, const Draw *was, int block) {
  static float made[GX_CONSTANT_BYTES / sizeof(float)];
  uint32_t bytes = d->blocks[block].bytes;
  if (!bytes) return;
  const float *to = block_floats(now, d, block), *from = was && was->blocks[block].bytes == bytes ? block_floats(before, was, block) : 0;
  int rows = (int)(bytes / (ROW_FLOATS * sizeof(float)));
  memcpy(made, to, bytes);
  if (from) for (int r = 0; r < rows; r++) row_between(made + r * ROW_FLOATS, from + r * ROW_FLOATS, to + r * ROW_FLOATS);
  if (block == CONSTANTS_MATRICES && rows == ROWS) {
    for (uint64_t left = d->rows; left; left &= left - 1) {
      int r = __builtin_ctzll(left);
      if (r > ROWS - 3) continue;
      const float *there = to + r * ROW_FLOATS, *here = from ? from + r * ROW_FLOATS : 0;
      float back[MATRIX_FLOATS];
      if (!here && camera_known && d->perspective) multiply(back, camera_back, there), here = back;
      if (here) for (int i = 0; i < MATRIX_FLOATS; i++) made[r * ROW_FLOATS + i] = between(here[i], there[i]);
    }
  }
  under->constants_send(block, made, bytes);
}

static void send_draw_values(const Draw *d, const Draw *was) {
  uint32_t bytes = d->blocks[CONSTANTS_DRAW].bytes;
  if (!bytes) return;
  float made[GX_CONSTANT_BYTES / sizeof(float)];
  memcpy(made, block_floats(now, d, CONSTANTS_DRAW), bytes);
  if (was && was->blocks[CONSTANTS_DRAW].bytes == bytes && bytes >= BLENDED_DRAW_FLOATS * sizeof(float)) {
    const float *from = block_floats(before, was, CONSTANTS_DRAW);
    for (int i = 0; i < BLENDED_DRAW_FLOATS; i++) made[i] = between(from[i], made[i]);
  }
  under->constants_send(CONSTANTS_DRAW, made, bytes);
}

// Vertices the game moved itself, such as a particle's or a gauge's.
static const Vertex *vertices_between(const Draw *d, const Draw *was) {
  static Vertex *made;
  static size_t room;
  const Vertex *to = (const Vertex *)(now->data + d->vertices);
  if (!was) return to;
  const Vertex *from = (const Vertex *)(before->data + was->vertices);
  if (!memcmp(from, to, (size_t)d->count * sizeof *to)) return to;
  made = grown(made, &room, (size_t)d->count, sizeof *made);
  memcpy(made, to, (size_t)d->count * sizeof *to);
  for (int i = 0; i < d->count; i++) {
    if (from[i].matrix[VERTEX_MATRIX_POSITION] != to[i].matrix[VERTEX_MATRIX_POSITION]) continue;
    for (int k = 0; k < 3; k++) {
      made[i].position[k] = between(from[i].position[k], to[i].position[k]);
      made[i].normal[k] = between(from[i].normal[k], to[i].normal[k]);
    }
    for (int k = 0; k < 4; k++) made[i].color[0][k] = between(from[i].color[0][k], to[i].color[0][k]);
  }
  return made;
}

static void replay_draw(const Draw *d) {
  if (d->aside) return;
  const Draw *was = d->partner >= 0 ? &before->draws[d->partner] : 0;
  for (int block = 0; block < CONSTANTS_BLOCKS; block++) {
    if (block == CONSTANTS_DRAW) send_draw_values(d, was);
    else if (block == CONSTANTS_MATRICES || block == CONSTANTS_NORMALS || block == CONSTANTS_POST) send_rows(d, was, block);
    else if (d->blocks[block].bytes) under->constants_send(block, now->data + d->blocks[block].at, d->blocks[block].bytes);
  }
  under->vertices_send(vertices_between(d, was), d->count);
  under->draw(d->primitive, d->count);
}

static void hold(const Holding *what, const Log *log) {
  under->shader_use(what->shader);
  under->render_state(&what->state);
  under->viewport(&what->viewport);
  under->scissor(&what->scissor);
  for (int map = 0; map < MAX_TEXTURE_MAPS; map++) bind(map, &what->bound[map]);
  for (int i = 0; i < CONSTANTS_BLOCKS; i++) if (what->blocks[i].bytes) under->constants_send(i, log->data + what->blocks[i].at, what->blocks[i].bytes);
}

void gx_between_replay(float how_far) {
  part = how_far;
  int unchanged = gx_draw_unchanged;
  gx_draw_unchanged = 0;
  gx_between_replaying = 1;
  replays++;
  hold(&now->first, now);
  for (uint32_t i = 0; i < now->event_count; i++) {
    const Event *e = &now->events[i];
    switch (e->kind) {
    case EVENT_SHADER: under->shader_use(e->shader); break;
    case EVENT_STATE: under->render_state(&e->state); break;
    case EVENT_VIEWPORT: under->viewport(&e->viewport); break;
    case EVENT_SCISSOR: under->scissor(&e->scissor); break;
    case EVENT_BIND: bind(e->map, &e->bound); break;
    case EVENT_DRAW: replay_draw(&now->draws[e->draw]); break;
    case EVENT_CLEAR: under->clear(&e->clear); break;
    case EVENT_COPY_COLOR:
      if (!e->aside) under->copy_color(twin_for(e->copy.to), &e->copy.from, e->copy.width, e->copy.height, e->copy.channels, e->smooth);
      break;
    case EVENT_COPY_DEPTH: under->copy_depth(twin_for(e->copy.to), &e->copy.from, e->copy.width, e->copy.height); break;
    }
  }
  replays++;  // So what follows reads the game's own copies.
  hold(&holding, now);
  gx_between_replaying = 0;
  gx_draw_unchanged = unchanged;
}
