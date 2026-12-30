// Poses of the port's own for a model with Sonic's skeleton: the low kick (own_kick.c) and Super
// Sonic's flight (super_flight.c). They are worked out from the model's skeleton: the hips, the
// feet and the hands go to places seen from his root (x to his left, y up, z ahead), and the
// bones between are pointed there.
#ifndef OWN_POSE_H
#define OWN_POSE_H
#include <math.h>
#include <string.h>

#include "own_kick.h"

enum { BONES = 55 };
enum { HIPS = 2, SPINE = 3, CHEST = 4, NECK = 5, HEAD = 6, FIRST_NEEDLE = 9, LAST_NEEDLE = 20, SHOULDER_L = 24, ARM_L = 25, FOREARM_L = 27, HAND_L = 28,
       SHOULDER_R = 31, ARM_R = 32, FOREARM_R = 34, HAND_R = 35, WRIST_L = 30, WRIST_R = 37, ELBOW_L = 26, ELBOW_R = 33, TAIL = 40, THIGH_L = 42, CALF_L = 43,
       FOOT_L = 44, TOE_L = 45, SOCKS_L = 46, KNEE_L = 47, THIGH_R = 48, CALF_R = 49, FOOT_R = 50, TOE_R = 51, SOCKS_R = 52, KNEE_R = 53 };
#define TAU 6.2831853f

typedef struct { float m[3][3]; } Turn;
typedef struct { float x, y, z; } Point;
static inline Point point(float x, float y, float z) { return (Point){x, y, z}; }
static inline Point minus(Point a, Point b) { return point(a.x - b.x, a.y - b.y, a.z - b.z); }
static inline Point plus(Point a, Point b, float t) { return point(a.x + b.x * t, a.y + b.y * t, a.z + b.z * t); }
static inline float dot(Point a, Point b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
static inline Point cross(Point a, Point b) { return point(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
static inline float length(Point a) { return sqrtf(dot(a, a)); }
static inline Point unit(Point a) { float size = length(a); return size > 1e-6f ? point(a.x / size, a.y / size, a.z / size) : point(0, 1, 0); }
static inline Turn times(Turn a, Turn b) {
  Turn out;
  for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) out.m[r][c] = a.m[r][0] * b.m[0][c] + a.m[r][1] * b.m[1][c] + a.m[r][2] * b.m[2][c];
  return out;
}
static inline Turn back(Turn a) {
  Turn out;
  for (int r = 0; r < 3; r++) for (int c = 0; c < 3; c++) out.m[r][c] = a.m[c][r];
  return out;
}
static inline Point turned(Turn a, Point p) {
  return point(a.m[0][0] * p.x + a.m[0][1] * p.y + a.m[0][2] * p.z, a.m[1][0] * p.x + a.m[1][1] * p.y + a.m[1][2] * p.z, a.m[2][0] * p.x + a.m[2][1] * p.y + a.m[2][2] * p.z);
}
static inline Turn around(Point axis, float angle) {
  float c = cosf(angle), s = sinf(angle), t = 1 - c, x = axis.x, y = axis.y, z = axis.z;
  return (Turn){{{t * x * x + c, t * x * y - s * z, t * x * z + s * y}, {t * x * y + s * z, t * y * y + c, t * y * z - s * x}, {t * x * z - s * y, t * y * z + s * x, t * z * z + c}}};
}
// The shortest turn that takes one direction to another.
static inline Turn aim(Point from, Point to) {
  from = unit(from), to = unit(to);
  Point axis = cross(from, to);
  float s = length(axis), c = dot(from, to);
  if (s < 1e-5f) return around(point(0, 1, 0), c > 0 ? 0 : TAU / 2);
  return around(unit(axis), atan2f(s, c));
}
static inline void to_quaternion(Turn a, float *q) {
  float trace = a.m[0][0] + a.m[1][1] + a.m[2][2];
  if (trace > 0) {
    float s = sqrtf(trace + 1) * 2;
    q[3] = s / 4, q[0] = (a.m[2][1] - a.m[1][2]) / s, q[1] = (a.m[0][2] - a.m[2][0]) / s, q[2] = (a.m[1][0] - a.m[0][1]) / s;
    return;
  }
  int i = a.m[1][1] > a.m[0][0] ? 1 : 0;
  if (a.m[2][2] > a.m[i][i]) i = 2;
  int j = (i + 1) % 3, k = (i + 2) % 3;
  float s = sqrtf(a.m[i][i] - a.m[j][j] - a.m[k][k] + 1) * 2;
  q[i] = s / 4, q[3] = (a.m[k][j] - a.m[j][k]) / s, q[j] = (a.m[j][i] + a.m[i][j]) / s, q[k] = (a.m[k][i] + a.m[i][k]) / s;
}

static inline float ease(float from, float to, float at) {
  float t = (at - from) / (to - from);
  t = t < 0 ? 0 : t > 1 ? 1 : t;
  return t * t * (3 - 2 * t);
}

typedef struct { const OwnKickBone *rest; Turn moved[BONES]; Point place[BONES]; int set[BONES]; } Pose;
static inline Point rest_of(const Pose *p, int bone) { return point(p->rest[bone].place[0], p->rest[bone].place[1], p->rest[bone].place[2]); }

// Where a bone is once its parent has moved.
static inline void follow(Pose *p, int bone) {
  int parent = p->rest[bone].parent;
  p->place[bone] = plus(p->place[parent], turned(p->moved[parent], minus(rest_of(p, bone), rest_of(p, parent))), 1);
}

// Two bones that end at a place, bent towards a side.
static inline void reach(Pose *p, int upper, int lower, int end, Point to, Point side) {
  follow(p, upper);
  Point start = p->place[upper], way = minus(to, start), along = unit(way);
  float a = length(minus(rest_of(p, lower), rest_of(p, upper))), b = length(minus(rest_of(p, end), rest_of(p, lower)));
  float far = length(way), most = (a + b) * 0.998f, least = fabsf(a - b) * 1.05f;
  far = far > most ? most : far < least ? least : far;
  float down = (a * a - b * b + far * far) / (2 * far), out = sqrtf(fmaxf(0, a * a - down * down));
  Point bend = unit(plus(side, along, -dot(side, along)));
  Point joint = plus(plus(start, along, down), bend, out);
  p->moved[upper] = aim(minus(rest_of(p, lower), rest_of(p, upper)), minus(joint, start)), p->set[upper] = 1;
  follow(p, lower);
  p->moved[lower] = aim(minus(rest_of(p, end), rest_of(p, lower)), minus(plus(start, along, far), p->place[lower])), p->set[lower] = 1;
}

static inline Point between(Point a, Point b, float t) { return plus(plus(point(0, 0, 0), a, 1 - t), b, t); }

static inline Turn rest_turn(const OwnKickBone *bone) {
  Turn t;
  memcpy(t.m, bone->turn, sizeof t.m);
  return t;
}

// Three directions square to one another: one, and what another has across it.
static inline Turn frame(Point one, Point other) {
  const Point a = unit(one), b = unit(plus(other, a, -dot(other, a))), c = cross(a, b);
  return (Turn){{{a.x, b.x, c.x}, {a.y, b.y, c.y}, {a.z, b.z, c.z}}};
}
// At rest his arms are straight out and his thumbs point ahead.
static inline Turn hand_turn(Point was, Point now, Point thumb) { return times(frame(now, thumb), back(frame(was, point(0, 0, 1)))); }

// A moved bone seen from its parent: how far it is from its place at rest (only the hips move) and
// its turn. All zeros for a bone left to the game.
static inline void seen_from_parent(const Pose *p, int bone, float *to) {
  int parent = p->rest[bone].parent;
  for (int i = 0; i < 7; i++) to[i] = 0;
  if (!p->set[bone] || parent < 0) return;
  Turn above = times(p->moved[parent], rest_turn(&p->rest[parent])), mine = times(p->moved[bone], rest_turn(&p->rest[bone]));
  to_quaternion(times(back(above), mine), to + 3);
  if (bone != HIPS) return;  // The others keep their place on their parents.
  Point moved = turned(back(above), minus(p->place[HIPS], rest_of(p, HIPS)));
  to[0] = moved.x, to[1] = moved.y, to[2] = moved.z;
}
#endif
