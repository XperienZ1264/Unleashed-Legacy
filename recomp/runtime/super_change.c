// The change into Super Sonic (super_change.h), of the port's own: its poses, its emeralds and its
// lights are all worked out here, and nothing of it is from any game's files.
//
// The seven emeralds come out of him as he draws himself in and leaves the ground. They go around
// him faster and faster on a leaning ring, close in on him, and he throws his arms and legs open
// in a burst of light that sends them away.
#include "super_change.h"
#include "super_idle.h"

#include <stdlib.h>

#include "gx.h"
#include "model_pose.h"
#include "modern_kick.h"
#include "own_pose.h"

enum { EMERALDS = 7, FLOATS = 7, CORNERS = 6, SIDES = 8, FACETS = SIDES * 4, TRAIL = 9, LIGHT_SIDE = 64, WHOLE_CIRCLE = 40 };
static const float COMES = 0.14f, OPENS = 0.12f;
static float now = -1;

void super_change_at(float seconds) { now = seconds; }
static float gone_for = -1;  // The way back's.
void super_leaves_at(float seconds) { gone_for = seconds; }
int super_change_on(void) { return now >= 0 || gone_for >= 0; }

// ---- His pose.
static void pose_at(Pose *p, float t) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};
  memset(p->set, 0, sizeof p->set);
  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  const float open = ease(SUPER_CHANGE_BURST - 0.02f, SUPER_CHANGE_BURST + OPENS, t), after = fmaxf(0, t - SUPER_CHANGE_BURST);
  // Drawn in, he shakes more and more as the light gathers. Thrown open, he swings back a little.
  const float shakes = (1 - open) * ease(0.5f, SUPER_CHANGE_BURST, t) * sinf(t * 95) * 0.012f, swing = open * expf(-5 * after) * cosf(after * 16);
  const float crouch = ease(0, 0.16f, t) * (1 - ease(0.2f, 0.6f, t)), rise = ease(0.2f, 1.1f, t);
  const float high = 0.5f - 0.13f * crouch + 0.3f * rise + open * (0.1f + 0.05f * swing) - 0.12f * ease(SUPER_CHANGE_BURST + 0.25f, SUPER_CHANGE_SECONDS, t);
  const Turn body = times(around(Y, 0), around(Z, shakes * 2));
  p->place[HIPS] = point(shakes, high, 0);
  p->moved[HIPS] = times(body, around(X, mix(0.38f, -0.16f - 0.1f * swing, open))), p->set[HIPS] = 1;
  p->moved[SPINE] = times(body, around(X, mix(0.66f, -0.3f - 0.12f * swing, open)));
  p->moved[CHEST] = times(body, around(X, mix(0.9f, -0.42f - 0.14f * swing, open)));
  p->moved[NECK] = times(body, around(X, mix(0.8f, -0.4f, open))), p->moved[HEAD] = times(body, around(X, mix(0.72f, -0.52f - 0.2f * swing, open)));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);

  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1;
    const int thigh = side ? THIGH_R : THIGH_L, calf = side ? CALF_R : CALF_L, foot = side ? FOOT_R : FOOT_L, toe = side ? TOE_R : TOE_L;
    // One knee is higher than the other, so that he isn't the same on both sides.
    Point in = point(0.08f * out, side ? -0.2f : -0.26f, side ? 0.03f : -0.05f), wide = point((0.17f + 0.02f * swing) * out, side ? -0.33f : -0.36f, side ? -0.02f : -0.1f);
    Point stands = point(0.1f * out, -0.36f, 0.02f), drawn = between(stands, in, ease(0.12f, 0.5f, t));
    Point there = plus(p->place[HIPS], between(drawn, wide, open), 1);
    if (!open) there.y = fmaxf(there.y, 0.158f);  // Not under the ground.
    reach(p, thigh, calf, foot, there, unit(between(point(0.25f * out, 0.1f, 1), point(0.6f * out, 0, 1), open)));
    p->moved[foot] = around(X, mix(0.55f * ease(0.12f, 0.5f, t), 0.75f, open)), p->moved[toe] = p->moved[foot];
    p->set[foot] = p->set[toe] = 1;
  }
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1;
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L;
    p->moved[shoulder] = p->moved[CHEST], p->set[shoulder] = 1;
    follow(p, shoulder);
    // Crossed over his chest, one before the other, and then thrown down and back.
    Point in = point(-0.05f * out, 0.13f + 0.03f * out, 0.2f + 0.03f * out), wide = point((0.33f + 0.03f * swing) * out, 0.03f + 0.05f * swing, -0.14f);
    reach(p, arm, forearm, hand, plus(p->place[HIPS], between(in, wide, open), 1), unit(between(point(0.8f * out, -0.6f, 0.2f), point(0.2f * out, -0.3f, -1), open)));
    p->moved[hand] = p->moved[forearm], p->set[hand] = 1;
  }
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}, {WRIST_L, FOREARM_L}, {WRIST_R, FOREARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

static OwnKickBone bones[BONES];
// The jolt of the way back, on top of the movement he is in.
static void jolt(uint32_t games) {
  const float after = gone_for - SUPER_LEAVES_FLASH, t = fmaxf(0, after);
  const float gathers = ease(0, SUPER_LEAVES_FLASH, gone_for) * (after < 0 ? 1 : 1 - ease(0, 0.08f, t));
  const float thrown = ease(-0.02f, 0.07f, after) * (1 - ease(0.16f, 0.6f, t));
  const float over = 0.22f * gathers - 0.26f * thrown;  // In on himself, and then open.
  const struct { int bone; Point axis; float angle; } turns[] = {
    {SPINE, {1, 0, 0}, over * 0.6f}, {CHEST, {1, 0, 0}, over * 0.6f}, {HEAD, {1, 0, 0}, over * 1.3f},
    {ARM_L, {0, 0, 1}, 0.75f * thrown - 0.15f * gathers}, {ARM_R, {0, 0, 1}, -0.75f * thrown + 0.15f * gathers},
  };
  for (unsigned i = 0; i < sizeof turns / sizeof *turns; i++) {
    const uint32_t at = games + (uint32_t)turns[i].bone * POSE_FLOATS * 4;
    const Point axis = turned(back(rest_turn(&bones[turns[i].bone])), turns[i].axis);  // As the bone has it.
    const float s = sinf(turns[i].angle / 2), b[4] = {axis.x * s, axis.y * s, axis.z * s, cosf(turns[i].angle / 2)};
    float a[4];
    for (uint32_t k = 0; k < 4; k++) a[k] = read_float(at + 12 + k * 4);
    const float turn[4] = {a[3] * b[0] + a[0] * b[3] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                           a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
    for (uint32_t k = 0; k < 4; k++) write_float(at + 12 + k * 4, turn[k]);
  }
}

static float began;  // The change's own time when it began: against a boss, not from its start.
void super_change_pose(uint32_t model) {
  static uint32_t bones_of;
  static Pose pose;
  static float last = -1;
  if (now < 0) last = -1;
  if (!super_change_on()) return;
  uint32_t games = read_word(model + MODEL_POSE), nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(games) || !in_memory(nodes)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  if (now < 0) { jolt(games); return; }
  if (last < 0 || now < last) began = now;
  last = now;
  pose.rest = bones;
  pose_at(&pose, now);
  const float part = ease(began, began + COMES, now) * (1 - ease(SUPER_CHANGE_LETS_GO - 0.1f, SUPER_CHANGE_SECONDS, now));
  for (int bone = HIPS; bone < BONES; bone++) {
    float to[FLOATS], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;  // The game's own.
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4) + to[i];
    pose_goes_to(games, bone, place, to + 3, part);
    pose_size_goes_to(games, bone, 0, part);
  }
}

// ---- The emeralds.
typedef struct { float row[3][4]; } Matrix;
static Matrix to_world, to_view;
static Matrix read_matrix(uint32_t address) {
  Matrix m;
  for (uint32_t i = 0; i < 12; i++) m.row[i / 4][i % 4] = read_float(address + i * 4);
  return m;
}
static Point move(const Matrix *m, Point p) {
  float to[3];
  for (int i = 0; i < 3; i++) to[i] = m->row[i][0] * p.x + m->row[i][1] * p.y + m->row[i][2] * p.z + m->row[i][3];
  return point(to[0], to[1], to[2]);
}
static Point seen(Point p) { return move(&to_view, move(&to_world, p)); }

static const float colors[EMERALDS][3] = {{0.05f, 0.85f, 0.25f}, {0.95f, 0.08f, 0.1f}, {0.1f, 0.25f, 1}, {1, 0.8f, 0.05f}, {0.65f, 0.12f, 0.95f}, {0.1f, 0.85f, 0.95f}, {0.85f, 0.88f, 0.92f}};
// Where an emerald is, seen from him, at a moment.
static Point emerald_at(int which, float t) {
  const float rest = ease(0.05f, 0.5f, t), closes = ease(SUPER_CHANGE_BURST - 0.3f, SUPER_CHANGE_BURST - 0.02f, t), away = fmaxf(0, t - SUPER_CHANGE_BURST);
  const float around_him = TAU * ((float)which / EMERALDS + 0.35f * t + 0.62f * t * t);
  float far = 0.95f * rest * (1 - 0.97f * closes), high = 0.5f + 0.3f * ease(0.2f, 1.1f, t);
  if (away > 0) far = 0.03f + 7.5f * away * (1 + away), high += 3 * away * away;
  const Point flat = point(cosf(around_him) * far, sinf(around_him + t) * far * 0.32f, sinf(around_him) * far);
  return plus(point(0, high + 0.06f, 0), flat, 1);
}
static float emerald_size(float t) { return 0.115f * ease(0.02f, 0.3f, t) * (1 - ease(SUPER_CHANGE_BURST + 0.2f, SUPER_CHANGE_BURST + 0.45f, t)) * (1 - 0.35f * ease(SUPER_CHANGE_BURST - 0.25f, SUPER_CHANGE_BURST, t)); }

static Vertex *put(Vertex *v, Point place, float s, float t, const float *color, float alpha) {
  memset(v, 0, sizeof *v);
  v->position[0] = place.x, v->position[1] = place.y, v->position[2] = place.z;
  v->uv[0][0] = s, v->uv[0][1] = t;
  for (int i = 0; i < 3; i++) v->color[0][i] = color[i];
  v->color[0][3] = alpha;
  return v + 1;
}

// A cut gem: a flat top, a band of slopes around it and a long point below. What it shows of its far side goes first.
static Vertex *gem(Vertex *v, int which, float t) {
  Point corner[FACETS][3];
  int facets = 0;
  Point top[SIDES], edge[SIDES];
  for (int i = 0; i < SIDES; i++) {
    const float a = TAU * (float)i / SIDES, half = a + TAU / SIDES / 2;
    top[i] = point(cosf(half) * 0.6f, 0.5f, sinf(half) * 0.6f), edge[i] = point(cosf(a), 0.12f, sinf(a));
  }
  for (int i = 0; i < SIDES; i++) {
    const int j = (i + 1) % SIDES;
    const Point set[4][3] = {{point(0, 0.5f, 0), top[i], top[j]}, {top[i], edge[i], edge[j]}, {top[i], edge[j], top[j]}, {point(0, -1, 0), edge[j], edge[i]}};
    memcpy(corner[facets], set, sizeof set), facets += 4;
  }
  const float size = emerald_size(t), turns = t * 5 + (float)which;
  const Point at = emerald_at(which, t);
  const Turn lie = times(around(point(0, 0, 1), 0.35f), around(point(0, 1, 0), turns));
  const Point sun = unit(point(0.35f, 0.75f, 0.55f));  // From over the camera's shoulder.
  for (int near = 0; near < 2; near++) for (int i = 0; i < facets; i++) {
    Point p[3];
    for (int k = 0; k < 3; k++) p[k] = seen(plus(at, turned(lie, corner[i][k]), size));
    Point out = unit(cross(minus(p[1], p[0]), minus(p[2], p[0])));
    const Point middle = plus(plus(p[0], p[1], 1), p[2], 1), eye = unit(point(-middle.x, -middle.y, -middle.z)), centre = seen(at);
    if (dot(out, minus(plus(point(0, 0, 0), middle, 1 / 3.0f), centre)) < 0) out = point(-out.x, -out.y, -out.z);
    const float faces = dot(out, eye);
    if ((faces > 0) != near) continue;
    const float light = fmaxf(0, dot(out, sun)), shine = powf(fmaxf(0, dot(unit(plus(sun, eye, 1)), out)), 24), rim = powf(1 - fabsf(faces), 3);
    const float bright = near ? 0.3f + 0.75f * light + 0.15f * rim : 0.55f + 0.6f * powf(fabsf(dot(out, sun)), 4), alpha = near ? 0.72f : 1;
    float color[3];
    for (int c = 0; c < 3; c++) color[c] = fminf(1, colors[which][c] * bright + (near ? 0.95f * shine + 0.18f * rim : 0.1f)) * alpha;
    for (int k = 0; k < 3; k++) v = put(v, p[k], 0.5f, 0.5f, color, alpha);
  }
  return v;
}

// A round light that faces the camera, brought a little nearer than what it is on.
static const int square[CORNERS][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
static Vertex *light_seen(Vertex *v, Point eye, float size, const float *color, float alpha, float nearer) {
  const float far = length(eye), part = far > 2 * nearer ? 1 - nearer / far : 0.5f;
  for (int i = 0; i < CORNERS; i++) {
    const Point p = point(eye.x + (square[i][0] ? size : -size), eye.y + (square[i][1] ? size : -size), eye.z);
    v = put(v, point(p.x * part, p.y * part, p.z * part), (float)square[i][0], (float)square[i][1], color, alpha);
  }
  return v;
}
static Vertex *light(Vertex *v, Point at, float size, const float *color, float alpha, float nearer) { return light_seen(v, seen(at), size, color, alpha, nearer); }
static Vertex *trail(Vertex *v, int which, float t) {
  const float width = emerald_size(t) * 0.75f, strong = 0.55f * ease(0.35f, 0.9f, t);
  Point eye[TRAIL + 1], side[TRAIL + 1];
  for (int i = 0; i <= TRAIL; i++) eye[i] = seen(emerald_at(which, fmaxf(0.05f, t - (float)i * 0.014f)));
  for (int i = 0; i <= TRAIL; i++) side[i] = unit(cross(minus(eye[i ? i - 1 : 0], eye[i < TRAIL ? i + 1 : TRAIL]), eye[i]));
  for (int i = 0; i < TRAIL; i++) for (int k = 0; k < CORNERS; k++) {
    const int at = i + square[k][0];
    const float left = 1 - (float)at / TRAIL;
    v = put(v, plus(eye[at], side[at], (square[k][1] ? width : -width) * left), 0.5f, (float)square[k][1], colors[which], strong * left);
  }
  return v;
}

static void make_pictures(void) {
  static uint8_t round[LIGHT_SIDE * LIGHT_SIDE * 4], plain[4 * 4 * 4];
  memset(plain, 255, sizeof plain);
  for (int y = 0; y < LIGHT_SIDE; y++) for (int x = 0; x < LIGHT_SIDE; x++) {
    const float a = ((float)x + 0.5f) / LIGHT_SIDE * 2 - 1, b = ((float)y + 0.5f) / LIGHT_SIDE * 2 - 1, r = fminf(1, sqrtf(a * a + b * b)), fall = 1 - r;
    uint8_t *to = round + (y * LIGHT_SIDE + x) * 4;
    to[0] = to[1] = to[2] = 255, to[3] = (uint8_t)(255 * fminf(1, fall * fall * (0.6f + 1.4f * fall * fall)));
  }
  gx_extra_picture(GX_EXTRA_GEMS, 4, 4, plain);
  gx_extra_picture(GX_EXTRA_GEM_LIGHT, LIGHT_SIDE, LIGHT_SIDE, round);
}

// ---- The light of the way back.
enum { SPARKS = 72 };
static float chance(int which, int of) {  // From 0 to 1, always the same for each.
  uint32_t a = (uint32_t)which * 2654435761u ^ (uint32_t)of * 1597334677u;
  a ^= a >> 15, a *= 2246822519u, a ^= a >> 13;
  return (float)(a & 0xffff) / 65535;
}
static Vertex *leaves(Vertex *v) {
  static struct { Point from, goes; int born; } sparks[SPARKS];
  static Point his, moves;
  static float last = -1;
  static const float gold[3] = {1, 0.72f, 0.18f}, white[3] = {1, 0.95f, 0.78f}, blue[3] = {0.35f, 0.6f, 1};
  const float t = gone_for, flash = SUPER_LEAVES_FLASH, after = t - flash, step = t - last;
  const Point root = move(&to_world, point(0, 0, 0)), up = point(0, 0.55f, 0);
  if (last < 0 || step < 0) {
    for (int i = 0; i < SPARKS; i++) sparks[i].born = 0;
    moves = point(0, 0, 0), his = root;
  } else if (step > 0.001f) moves = plus(point(0, 0, 0), minus(root, his), 1 / step), his = root;
  last = t;
  if (length(moves) > 90) moves = point(0, 0, 0);  // Set down somewhere else.
  // His light closes in, from around him, and flashes.
  const float closes = ease(0, flash, t);
  if (after < 0) {
    v = light(v, up, mix(1.5f, 0.55f, closes), gold, 0.75f * closes, 0.5f);
    for (int i = 0; i < 12; i++) {  // Rays that come into him.
      const float a = TAU * ((float)i + chance(i, 1)) / 12, far = mix(1.3f, 0.1f, ease(0, 1, closes + 0.25f * chance(i, 2) - 0.12f));
      v = light(v, plus(up, point(cosf(a) * far, sinf(a) * far, 0.3f * sinf(a * 3)), 1), 0.09f, white, 0.8f * closes, 0.3f);
    }
  }
  if (after > -0.05f && after < 0.35f) {
    const float left = 1 - ease(0, 0.35f, after), comes = ease(-0.05f, 0.01f, after);
    v = light(v, up, 0.9f + 1.6f * ease(0, 0.2f, after), gold, 0.8f * left * comes, 0.7f);
    for (int i = 0; i < 4; i++) v = light(v, point(0, 0.2f + 0.25f * (float)i, 0), 0.5f, white, 0.8f * left * left * comes, 0.6f);
  }
  if (after > 0 && after < 0.45f) {  // Two rings go out of him, one gold and one of his own blue behind it.
    for (int ring = 0; ring < 2; ring++) {
      const float since = after - 0.07f * (float)ring;
      if (since <= 0) continue;
      const float far = 0.3f + 4.2f * since * (1.5f - since), wide = 0.16f * (1 - since * 1.6f), strong = (ring ? 0.55f : 0.7f) * (1 - ease(0.02f, 0.38f, since));
      Point middle = seen(up);
      const float nearer = fminf(1.4f, length(middle) * 0.5f) / length(middle);  // Out of the ground behind him.
      for (int i = 0; i < WHOLE_CIRCLE; i++) for (int k = 0; k < CORNERS; k++) {
        const float a = TAU * (float)(i + square[k][0]) / WHOLE_CIRCLE, r = far + (square[k][1] ? wide : -wide);
        v = put(v, between(plus(middle, point(cosf(a) * r, sinf(a) * r, 0), 1), point(0, 0, 0), nearer), 0.5f, (float)square[k][1], ring ? blue : gold, strong);
      }
    }
  }
  // What was gold of him: it leaves him from the flash on, goes with him a little and stays behind.
  for (int i = 0; i < SPARKS; i++) {
    const float birth = 0.02f + 0.28f * chance(i, 3) * chance(i, 4), age = after - birth, life = 0.55f + 0.5f * chance(i, 5);
    if (age < 0 || age > life) continue;
    if (!sparks[i].born) {
      const float a = TAU * chance(i, 6), out = 0.12f + 0.16f * chance(i, 7), fast = 0.7f + 1.5f * chance(i, 8);
      const Point way = point(cosf(a), 0.9f * chance(i, 9), sinf(a));
      const Point at = point(way.x * out, 0.15f + 0.85f * chance(i, 10), way.z * out);
      sparks[i].born = 1, sparks[i].from = move(&to_world, at);
      sparks[i].goes = plus(plus(minus(move(&to_world, plus(at, way, fast)), sparks[i].from), moves, 0.8f), point(0, 0.5f, 0), 1);
    }
    Point at = plus(sparks[i].from, sparks[i].goes, (1 - expf(-3.5f * age)) / 3.5f);
    at.y += 0.35f * age * age;
    const float gone = age / life, size = (0.04f + 0.06f * chance(i, 11)) * (1 - 0.6f * gone), blinks = 0.75f + 0.25f * sinf(age * 40 + (float)i);
    const Point eye = move(&to_view, at);
    v = light_seen(v, eye, size * 2.6f, gold, 0.55f * (1 - gone) * blinks, 0.05f);
    v = light_seen(v, eye, size, white, (1 - gone * gone) * blinks, 0.06f);
  }
  return v;
}

void super_change_drawn(uint32_t world, uint32_t view) {
  static Vertex vertices[2048];
  static int made;
  if (!super_change_on() || !in_memory(world) || !in_memory(view)) return;
  if (!made) make_pictures(), made = 1;
  to_world = read_matrix(world), to_view = read_matrix(view);
  if (now < 0) {
    const Vertex *end = leaves(vertices);
    enum { AT_ONCE = 1020 };  // As many as are drawn together, in whole squares.
    for (const Vertex *from = vertices; from < end; from += AT_ONCE) gx_extra_draw(GX_EXTRA_GEM_LIGHT, from, end - from < AT_ONCE ? (int)(end - from) : AT_ONCE);
    return;
  }
  const float t = now, burst = SUPER_CHANGE_BURST, after = t - burst;
  static const float gold[3] = {1, 0.78f, 0.25f}, white[3] = {1, 0.96f, 0.8f};
  const Point him = point(0, 0.6f + 0.3f * ease(0.2f, 1.1f, t), 0);
  Vertex *v = vertices;
  if (emerald_size(t) > 0.001f) {
    for (int i = 0; i < EMERALDS; i++) v = gem(v, i, t);
    gx_extra_draw(GX_EXTRA_GEMS, vertices, (int)(v - vertices));
    v = vertices;
    for (int i = 0; i < EMERALDS; i++) v = trail(v, i, t), v = light(v, emerald_at(i, t), emerald_size(t) * 3.2f, colors[i], 0.55f, 0.05f);
  }
  // The light that gathers in him, and the burst.
  const float gathers = ease(0.45f, burst, t) * (after > 0 ? 0 : 1);
  if (gathers > 0) v = light(v, him, 0.35f + 0.5f * gathers + 0.04f * sinf(t * 70), gold, 0.75f * gathers, 0.4f);
  if (after > -0.05f && after < 0.4f) {
    const float left = 1 - ease(0.02f, 0.4f, after), grows = ease(-0.05f, 0.1f, after);
    v = light(v, him, 0.6f + 1.9f * grows + after, gold, 0.75f * left * grows, 0.6f);
    v = light(v, him, 0.3f + 0.8f * grows, white, 0.9f * left * left * left * grows, 0.65f);
  }
  if (after > 0 && after < 0.5f) {  // A ring of light goes out from him, level with the ground.
    const float far = 0.4f + 5 * after * (1.6f - after), wide = 0.32f * (1 - after), strong = 0.8f * (1 - ease(0.05f, 0.5f, after));
    for (int i = 0; i < WHOLE_CIRCLE; i++) for (int k = 0; k < CORNERS; k++) {
      const float a = TAU * (float)(i + square[k][0]) / WHOLE_CIRCLE, r = far + (square[k][1] ? wide : -wide);
      v = put(v, seen(plus(him, point(cosf(a) * r, 0, sinf(a) * r), 1)), 0.5f, (float)square[k][1], gold, strong);
    }
  }
  if (v != vertices) gx_extra_draw(GX_EXTRA_GEM_LIGHT, vertices, (int)(v - vertices));
}

void super_idle_drawn(uint32_t world, uint32_t view) {
  static Vertex vertices[(WHOLE_CIRCLE + 3) * CORNERS];
  static int made;
  static const float LASTS = 0.7f, gold[3] = {1, 0.78f, 0.25f}, white[3] = {1, 0.96f, 0.8f};
  const float after = super_idle_burst();
  if (after < 0 || after > LASTS || !in_memory(world) || !in_memory(view)) return;
  if (!made) make_pictures(), made = 1;
  to_world = read_matrix(world), to_view = read_matrix(view);
  const float grows = ease(0, 0.12f, after), goes = 1 - ease(0.1f, LASTS, after), far = 0.3f + 3.4f * after * (1.6f - after), wide = 0.22f * (1 - after);
  const Point him = point(0, 0.55f, 0);
  Vertex *v = vertices;
  // On the ground: all around him, and a ring that goes out.
  for (int k = 0; k < CORNERS; k++) {
    const float size = 0.6f + 2 * grows;
    v = put(v, seen(point(square[k][0] ? size : -size, 0.04f, square[k][1] ? size : -size)), (float)square[k][0], (float)square[k][1], gold, 0.85f * goes * grows);
  }
  for (int i = 0; i < WHOLE_CIRCLE; i++) for (int k = 0; k < CORNERS; k++) {
    const float a = TAU * (float)(i + square[k][0]) / WHOLE_CIRCLE, r = far + (square[k][1] ? wide : -wide);
    v = put(v, seen(point(cosf(a) * r, 0.07f, sinf(a) * r)), 0.5f, (float)square[k][1], gold, 0.8f * goes);
  }
  v = light(v, him, 0.5f + 1.1f * grows, gold, 0.6f * goes * grows, 0.5f);
  v = light(v, him, 0.25f + 0.5f * grows, white, 0.7f * goes * goes * goes * grows, 0.55f);
  gx_extra_draw(GX_EXTRA_GEM_LIGHT, vertices, (int)(v - vertices));
}
