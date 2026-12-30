// The port's own low kick (own_kick.h): he drops onto his left foot, throws the right leg out
// flat and sweeps a whole turn with it, with an arm down for balance, and stands up again.
//
// It is worked out from the model's own skeleton, not kept as an animation: each moment says
// where the hips, the feet and the hands go, seen from his root (x to his left, y up, z ahead),
// and the bones between are pointed there. The sweeping foot goes where the trail that
// modern_kick.c draws has its head.
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "own_pose.h"

enum { FLOATS = 7, FRAMES = 50 };
static const float RATE = 60, SWEEP_FROM = 0.2f, SWEEP_SECONDS = 0.5f;

static void pose_at(Pose *p, float seconds) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};
  memset(p->set, 0, sizeof p->set);
  float low = ease(0, 0.17f, seconds) * (1 - ease(0.66f, 0.82f, seconds));  // How far down he is.
  float out = ease(0.08f, 0.22f, seconds) * (1 - ease(0.66f, 0.8f, seconds));  // How far out the leg is.
  // The leg goes out to his right and a little ahead, at this angle around him; his whole body turns so
  // that it points where the trail's head is, winding up before it and ending where he began.
  const Point leg_way = {-0.93f, 0, 0.37f};
  float leg_angle = atan2f(leg_way.z, leg_way.x), first = TAU / 2 - leg_angle, turn;
  if (seconds < SWEEP_FROM) turn = first * ease(0, SWEEP_FROM, seconds);
  else turn = first - TAU * (seconds - SWEEP_FROM) / SWEEP_SECONDS;
  float last = -TAU, end = SWEEP_FROM + SWEEP_SECONDS;
  if (seconds > end - 0.04f) {
    float before = first - TAU * (end - 0.04f - SWEEP_FROM) / SWEEP_SECONDS;
    turn = before + (last - before) * (1 - powf(1 - fminf(1, (seconds - end + 0.04f) / 0.1f), 2));
  }
  Turn body = around(Y, -turn);  // Around y, a turn takes z towards x: the trail's angle goes the other way.

  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  Point hips = between(rest_of(p, HIPS), point(0.03f, 0.235f, -0.06f), low);
  p->place[HIPS] = turned(body, hips);
  // The hips tip away from the leg, and the chest over the other knee.
  Turn tilt = times(around(Z, -0.38f * low), around(X, 0.2f * low));
  p->moved[HIPS] = times(body, tilt), p->set[HIPS] = 1;
  p->moved[SPINE] = times(body, times(around(Z, -0.42f * low), around(X, 0.36f * low)));
  p->moved[CHEST] = times(body, times(around(Y, 0.35f * out), times(around(Z, -0.4f * low), around(X, 0.48f * low))));
  // The head keeps nearly level and looks along the leg.
  p->moved[NECK] = p->moved[HEAD] = times(body, times(around(Y, -0.55f * out), around(Z, -0.1f * low)));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);

  Point still_l = rest_of(p, FOOT_L), still_r = rest_of(p, FOOT_R);
  Point under = point(0.09f, still_l.y, 0.02f), thrown = plus(point(-0.02f, 0.13f, 0.0f), leg_way, 0.42f);
  reach(p, THIGH_L, CALF_L, FOOT_L, turned(body, between(still_l, under, low)), turned(body, unit(point(0.35f, 0.2f, 1))));
  reach(p, THIGH_R, CALF_R, FOOT_R, turned(body, between(between(still_r, point(-0.1f, still_r.y, 0.03f), low), thrown, out)), turned(body, unit(point(0, 1, 0.4f))));
  // One foot stays flat; the other's toes point along the leg, sole to the ground.
  p->moved[FOOT_L] = p->moved[TOE_L] = times(body, around(Y, 0.35f * low));
  p->moved[FOOT_R] = p->moved[TOE_R] = times(body, times(around(leg_way, 0.35f * out), around(Y, -1.15f * out)));
  p->set[FOOT_L] = p->set[TOE_L] = p->set[FOOT_R] = p->set[TOE_R] = 1;

  // The left hand goes down beside him and the right one swings out behind.
  for (int side = 0; side < 2; side++) {
    int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L;
    p->moved[shoulder] = p->moved[CHEST], p->set[shoulder] = 1;
    follow(p, shoulder);
    Point loose = turned(body, plus(hips, point(side ? -0.17f : 0.17f, 0.03f, 0.08f), 1));
    Point there = turned(body, side ? point(-0.16f, 0.52f, -0.24f) : point(0.27f, 0.1f, -0.1f));
    reach(p, arm, forearm, hand, between(loose, there, low), turned(body, unit(side ? point(-0.4f, 0.3f, -1) : point(0.8f, 0.1f, -1))));
    p->moved[hand] = p->moved[forearm], p->set[hand] = 1;
  }
  // The quills and the tail trail behind the turn.
  float lag = 0.3f * out * (seconds < end ? 1 : 0.4f);
  for (int bone = FIRST_NEEDLE; bone <= LAST_NEEDLE; bone++) p->moved[bone] = times(around(Y, -lag * (p->rest[bone].parent == HEAD ? 0.6f : 1)), p->moved[HEAD]), p->set[bone] = 1;
  p->moved[TAIL] = p->moved[TAIL + 1] = times(around(Y, -lag), p->moved[HIPS]), p->set[TAIL] = p->set[TAIL + 1] = 1;
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}, {WRIST_L, FOREARM_L}, {WRIST_R, FOREARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

float *own_kick_movement(const OwnKickBone *bones, uint32_t *frames) {
  float *out = calloc((size_t)FRAMES * BONES * FLOATS, sizeof *out);
  static Pose pose;
  if (!out) return 0;
  pose.rest = bones;
  for (int frame = 0; frame < FRAMES; frame++) {
    pose_at(&pose, (float)frame / RATE);
    for (int bone = HIPS; bone < BONES; bone++) seen_from_parent(&pose, bone, out + (frame * BONES + bone) * FLOATS);
  }
  *frames = FRAMES;
  return out;
}

// A band of light, bright at its head and along its middle, torn into streaks towards its tail.
uint8_t *own_kick_trail(int *width, int *height) {
  enum { WIDE = 256, HIGH = 64 };
  uint8_t *out = malloc(WIDE * HIGH * 4);
  if (!out) return 0;
  for (int y = 0; y < HIGH; y++) {
    float v = ((float)y + 0.5f) / HIGH, across = 1 - fabsf(v - 0.5f) * 2;
    float streak = 0.5f + 0.25f * sinf((float)y * 1.7f) + 0.25f * sinf((float)y * 0.61f + 2);
    for (int x = 0; x < WIDE; x++) {
      float u = ((float)x + 0.5f) / WIDE, fade = powf(1 - u, 1.4f), torn = 1 - ease(0.1f + 0.8f * streak, 0.35f + 0.8f * streak, u) * 0.85f;
      float body = powf(across, 0.6f) * fade * torn, core = powf(across, 4) * powf(1 - u, 2.2f);
      uint8_t *p = out + (y * WIDE + x) * 4;
      p[0] = (uint8_t)(50 + 205 * core), p[1] = (uint8_t)(130 + 125 * core), p[2] = 255;
      p[3] = (uint8_t)(255 * fminf(1, body * 0.8f + core * 0.5f));
    }
  }
  *width = WIDE, *height = HIGH;
  return out;
}

// A round glow with four long points and four short ones.
uint8_t *own_kick_flash(int *width, int *height) {
  enum { SIDE = 128 };
  uint8_t *out = malloc(SIDE * SIDE * 4);
  if (!out) return 0;
  for (int y = 0; y < SIDE; y++) {
    for (int x = 0; x < SIDE; x++) {
      float u = ((float)x + 0.5f) / SIDE * 2 - 1, v = ((float)y + 0.5f) / SIDE * 2 - 1, r = sqrtf(u * u + v * v), edge = fmaxf(0, 1 - r);
      float a = (u + v) * 0.7071f, b = (u - v) * 0.7071f;
      float rays = expf(-fabsf(u) * 26) + expf(-fabsf(v) * 26) + 0.5f * (expf(-fabsf(a) * 34) + expf(-fabsf(b) * 34)) * edge;
      float light = expf(-r * r * 14) + rays * edge * edge * 0.8f;
      uint8_t *p = out + (y * SIDE + x) * 4;
      p[0] = p[1] = p[2] = 255, p[3] = (uint8_t)(255 * fminf(1, light) * ease(0, 0.12f, edge));
    }
  }
  *width = *height = SIDE;
  return out;
}
