// Super Sonic's reaction to his rank (super_ranks.h). In the game Super Sonic has none, and
// Sonic's would have him do what he does when he isn't Super Sonic. These are the port's own,
// worked out here from a few drawn poses each, and nothing of them is from any game's files:
// with an A he turns over in the air and thrusts his fist out, with a B he spins with a kick and
// ends low on one side, and with a C he hops, kicks and stands ready.
#include "super_ranks.h"

#include "model_pose.h"
#include "modern_kick.h"
#include "own_pose.h"

// A drawn pose and when it is. The hips are in metres from his place on the ground, and how he is turned in radians: over
// ahead, to his left, and to his side. The feet are from the hips, turned as he is; the hands from their shoulders, turned as
// his chest is, in lengths of the arm. The left one is always the first of the two.
enum { AT, HIPS_X, HIPS_Y, HIPS_Z, OVER, LEFT, ASIDE, CHEST_OVER, CHEST_LEFT, HEAD_OVER, HEAD_LEFT, FEET, HANDS = FEET + 6, VALUES = HANDS + 6, FLOATS = 7 };
static const float with_a[][VALUES] = {
  {0, 0, 0.62f, 0, 0, 0, 0, 0.05f, 0, 0, 0, 0.07f, -0.4f, 0.02f, -0.07f, -0.36f, 0.05f, -0.45f, -0.25f, 0.5f, 0.45f, -0.3f, 0.45f},
  {0.24f, 0, 0.34f, 0, 0.35f, 0, 0, 0.35f, 0, -0.35f, 0, 0.12f, -0.27f, 0.02f, -0.12f, -0.27f, 0.02f, 0.3f, -0.5f, -0.6f, -0.3f, -0.5f, -0.6f},
  {0.42f, 0, 0.72f, 0, 0.35f, 0.1f, 0, 0.05f, 0, 0, 0, 0.09f, -0.38f, -0.08f, -0.09f, -0.36f, 0, 0.4f, 0.6f, 0.4f, -0.4f, 0.6f, 0.4f},
  {0.64f, 0, 1.04f, 0, 2.3f, 0.9f, 0.1f, 0.6f, 0, 0.5f, 0, 0.08f, -0.16f, 0.17f, -0.08f, -0.12f, 0.15f, 0.1f, -0.65f, 0.45f, -0.1f, -0.65f, 0.45f},
  {0.84f, 0, 1.06f, 0, 4.4f, 2.9f, 0.1f, 0.6f, 0, 0.5f, 0, 0.08f, -0.16f, 0.17f, -0.08f, -0.12f, 0.15f, 0.1f, -0.65f, 0.45f, -0.1f, -0.65f, 0.45f},
  {1.04f, 0, 0.74f, 0, 6, 5.4f, 0, 0.1f, 0, 0, 0, 0.17f, -0.36f, 0.02f, -0.17f, -0.36f, -0.03f, 0.75f, 0.1f, 0, -0.75f, 0.1f, 0},
  {1.2f, 0, 0.3f, 0, TAU + 0.35f, 6, 0, 0.3f, -0.2f, -0.3f, 0, 0.24f, -0.23f, 0.1f, -0.24f, -0.23f, -0.05f, 0.5f, -0.6f, 0.1f, -0.35f, -0.3f, -0.55f},
  {1.42f, 0, 0.36f, -0.03f, TAU + 0.12f, 6, 0, 0.1f, -0.5f, -0.05f, 0.4f, 0.24f, -0.29f, 0.12f, -0.24f, -0.29f, -0.08f, 0.45f, -0.5f, 0, -0.3f, -0.3f, -0.5f},
  {1.6f, 0, 0.36f, 0.05f, TAU + 0.14f, 6.35f, 0, 0.12f, 0.55f, -0.1f, -0.5f, 0.24f, -0.29f, 0.1f, -0.24f, -0.29f, -0.16f, 0.35f, -0.45f, -0.45f, 0.22f, 0.12f, 0.95f},
  {1.85f, 0, 0.375f, 0.03f, TAU + 0.08f, 6.3f, 0, 0.06f, 0.42f, -0.08f, -0.4f, 0.24f, -0.3f, 0.12f, -0.24f, -0.3f, -0.14f, 0.38f, -0.45f, -0.42f, 0.18f, 0.08f, 0.88f},
};
static const float with_b[][VALUES] = {
  {0, 0, 0.62f, 0, 0, 0, 0, 0.05f, 0, 0, 0, 0.07f, -0.4f, 0.02f, -0.07f, -0.36f, 0.05f, -0.45f, -0.25f, 0.5f, 0.45f, -0.3f, 0.45f},
  {0.22f, 0, 0.36f, 0, 0.25f, -0.4f, 0, 0.25f, -0.4f, -0.25f, 0.4f, 0.12f, -0.29f, 0.02f, -0.12f, -0.29f, 0.02f, -0.2f, -0.4f, 0.55f, -0.5f, -0.4f, -0.4f},
  {0.42f, 0, 0.76f, 0, -0.1f, 0.6f, 0, 0, 0.2f, 0, 0, 0.1f, -0.2f, 0.22f, -0.08f, -0.36f, -0.12f, 0.7f, 0.2f, 0, -0.6f, 0.3f, 0.2f},
  {0.62f, 0, 0.88f, 0, -0.2f, 3, 0.1f, 0.1f, 0.2f, 0, 0, 0.05f, 0.06f, 0.36f, -0.05f, -0.16f, -0.32f, 0.75f, 0.1f, -0.2f, -0.55f, 0.1f, 0.5f},
  {0.82f, 0, 0.68f, 0, 0, 5.3f, 0, 0.1f, 0, 0, 0, 0.2f, -0.33f, 0.05f, -0.1f, -0.36f, -0.03f, 0.75f, 0.25f, 0, -0.7f, 0.1f, 0},
  {1, -0.1f, 0.285f, 0, 0.25f, 6, 0, 0.25f, 0, -0.2f, 0, 0.33f, -0.18f, 0.04f, -0.13f, -0.18f, 0.02f, 0.6f, -0.5f, 0.1f, -0.5f, -0.5f, 0.1f},
  {1.25f, -0.12f, 0.315f, 0, 0.14f, 6.35f, -0.1f, 0.1f, -0.1f, -0.1f, 0.15f, 0.33f, -0.22f, 0.05f, -0.12f, -0.22f, 0.03f, 0.8f, 0.05f, 0.25f, -0.4f, -0.45f, 0.1f},
  {1.5f, -0.12f, 0.305f, 0, 0.14f, 6.3f, -0.06f, 0.12f, -0.05f, -0.12f, 0.1f, 0.33f, -0.21f, 0.05f, -0.12f, -0.21f, 0.03f, 0.8f, -0.08f, 0.25f, -0.38f, -0.48f, 0.1f},
};
static const float with_c[][VALUES] = {
  {0, 0, 0.62f, 0, 0, 0, 0, 0.05f, 0, 0, 0, 0.07f, -0.4f, 0.02f, -0.07f, -0.36f, 0.05f, -0.45f, -0.25f, 0.5f, 0.45f, -0.3f, 0.45f},
  {0.24f, 0, 0.39f, 0, 0.2f, 0, 0, 0.2f, 0, -0.2f, 0, 0.1f, -0.32f, 0.02f, -0.1f, -0.32f, 0.02f, 0.45f, -0.55f, -0.3f, -0.45f, -0.55f, -0.3f},
  {0.44f, 0, 0.64f, 0, 0, -0.3f, 0, 0, -0.2f, 0, 0.2f, 0.07f, -0.37f, -0.08f, -0.08f, -0.2f, 0.16f, 0.65f, 0, 0.2f, -0.65f, -0.1f, 0},
  {0.64f, 0.02f, 0.475f, 0, -0.22f, 0.25f, 0, 0, 0.3f, 0.1f, -0.2f, 0.06f, -0.365f, 0.04f, -0.07f, 0, 0.38f, 0.7f, 0, -0.1f, -0.6f, -0.2f, -0.35f},
  {0.84f, 0.02f, 0.48f, 0, 0, 0.1f, 0, 0.05f, 0, 0, 0, 0.06f, -0.375f, 0.02f, -0.1f, -0.25f, 0.18f, 0.5f, -0.4f, 0.2f, -0.45f, -0.4f, 0.2f},
  {1.04f, 0, 0.46f, 0, 0.12f, -0.3f, 0, 0.12f, 0.1f, -0.1f, 0.2f, 0.1f, -0.355f, 0.12f, -0.13f, -0.355f, -0.06f, 0.3f, -0.6f, 0.2f, -0.6f, -0.1f, 0.5f},
  {1.3f, 0, 0.485f, 0, 0.05f, -0.35f, 0, 0.05f, 0.1f, -0.05f, 0.25f, 0.1f, -0.38f, 0.12f, -0.13f, -0.38f, -0.06f, 0.24f, -0.66f, 0.14f, -0.62f, -0.3f, 0.35f},
};

// A smooth way through the drawn poses.
static void value_at(const float (*keys)[VALUES], int count, float t, float *to) {
  int i = 0;
  while (i < count - 2 && t > keys[i + 1][AT]) i++;
  const float from = keys[i][AT], step = keys[i + 1][AT] - from, u = fmaxf(0, fminf(1, (t - from) / step));
  for (int v = 0; v < VALUES; v++) {
    const float a = keys[i][v], b = keys[i + 1][v];
    const float before = i ? (b - keys[i - 1][v]) / (keys[i + 1][AT] - keys[i - 1][AT]) : 0, after = i + 2 < count ? (keys[i + 2][v] - a) / (keys[i + 2][AT] - from) : 0;
    const float uu = u * u, uuu = uu * u;
    to[v] = (2 * uuu - 3 * uu + 1) * a + (uuu - 2 * uu + u) * step * before + (3 * uu - 2 * uuu) * b + (uuu - uu) * step * after;
  }
}


static void pose_at(Pose *p, int rank, float t) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};
  static const float GROUND = 0.158f;  // Where an ankle is with its foot on it.
  float at[VALUES];
  if (rank == RANK_A) value_at(with_a, sizeof with_a / sizeof *with_a, t, at);
  else if (rank == RANK_B) value_at(with_b, sizeof with_b / sizeof *with_b, t, at);
  else value_at(with_c, sizeof with_c / sizeof *with_c, t, at);
  const float breath = sinf(t * TAU * 0.55f) * ease(1.6f, 2.4f, t);
  memset(p->set, 0, sizeof p->set);
  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  const Turn faces = around(Y, at[LEFT]), body = times(faces, times(around(Z, at[ASIDE]), around(X, at[OVER])));
  p->place[HIPS] = point(at[HIPS_X], at[HIPS_Y] + 0.006f * breath, at[HIPS_Z]);
  p->moved[HIPS] = body, p->set[HIPS] = 1;
  const float over = at[CHEST_OVER] - 0.03f * breath;
  p->moved[SPINE] = times(body, times(around(Y, at[CHEST_LEFT] * 0.5f), around(X, over * 0.5f)));
  p->moved[CHEST] = times(body, times(around(Y, at[CHEST_LEFT]), around(X, over)));
  p->moved[HEAD] = times(p->moved[CHEST], times(around(Y, at[HEAD_LEFT]), around(X, at[HEAD_OVER] - over + 0.02f * breath)));
  p->moved[NECK] = times(p->moved[CHEST], times(around(Y, at[HEAD_LEFT] * 0.5f), around(X, (at[HEAD_OVER] - over) * 0.5f)));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1, *foot_at = at + FEET + side * 3, *hand_at = at + HANDS + side * 3;
    const int thigh = side ? THIGH_R : THIGH_L, calf = side ? CALF_R : CALF_L, foot = side ? FOOT_R : FOOT_L, toe = side ? TOE_R : TOE_L;
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L;
    // On the ground his feet go where he faces, however he bends.
    const float upright = 1 - ease(0.42f, 0.55f, at[HIPS_Y]);
    const Point from = point(foot_at[0], foot_at[1], foot_at[2]);
    Point there = plus(p->place[HIPS], between(turned(body, from), turned(faces, from), upright), 1);
    there.y = fmaxf(there.y, GROUND);
    reach(p, thigh, calf, foot, there, unit(between(turned(body, point(0.35f * out, 0.05f, 1)), turned(faces, point(0.35f * out, 0.05f, 1)), upright)));
    const float lifted = ease(GROUND + 0.02f, GROUND + 0.16f, there.y);
    p->moved[foot] = times(around(Y, at[LEFT] + 0.3f * out * (1 - lifted)), around(X, (remainderf(at[OVER], TAU) + 0.5f) * lifted)), p->moved[toe] = p->moved[foot];
    p->set[foot] = p->set[toe] = 1;
    p->moved[shoulder] = p->moved[CHEST], p->set[shoulder] = 1;
    follow(p, shoulder), follow(p, arm);
    const float whole = length(minus(rest_of(p, forearm), rest_of(p, arm))) + length(minus(rest_of(p, hand), rest_of(p, forearm)));
    reach(p, arm, forearm, hand, plus(p->place[arm], turned(p->moved[CHEST], point(hand_at[0], hand_at[1], hand_at[2])), whole), turned(p->moved[CHEST], unit(point(0.8f * out, -0.5f, -0.35f))));
    // His hand and its cuff go on from the forearm with the thumb ahead and up, however the arm came to be there.
    const Point along = unit(minus(rest_of(p, hand), rest_of(p, forearm)));
    p->moved[hand] = hand_turn(along, turned(p->moved[forearm], along), turned(p->moved[CHEST], unit(point(0, 0.7f, 1)))), p->set[hand] = 1;
    p->moved[side ? WRIST_R : WRIST_L] = p->moved[hand], p->set[side ? WRIST_R : WRIST_L] = 1;
  }
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

void super_rank_pose(uint32_t model, int rank, float seconds, float part) {
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  uint32_t games = read_word(model + MODEL_POSE), nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(games) || !in_memory(nodes)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  pose_at(&pose, rank, seconds);
  for (int bone = HIPS; bone < BONES; bone++) {
    float to[FLOATS], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;  // The game's own.
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4) + to[i];
    pose_goes_to(games, bone, place, to + 3, part);
    pose_size_goes_to(games, bone, 0, part);
  }
}
