// Super Sonic runs into a wall in his boost (super_wall.h). In the game Sonic is thrown on his back
// by it. This is the port's own, worked out here, and nothing of it is from any game's files: he
// stops himself with a hand on the wall, pushes off it, looks back over his shoulder and wags a
// finger of the other hand: no.
#include "super_wall.h"

#include "model_pose.h"
#include "modern_kick.h"
#include "own_pose.h"

enum { FLOATS = 7 };
static float now = -1;
void super_wall_at(float seconds) { now = seconds; }

// The right hand is the open one, and the left one points once it goes up.
uint32_t super_wall_hands(uint32_t shown, uint32_t first) {
  enum { OPEN_R = 4, FIST_L = 5, POINTS_L = 7 };
  if (now < 0 || now > SUPER_WALL_LETS_GO || first > 20) return shown;
  return (shown & ~(0xfffu << (first + 1))) | 1u << (first + OPEN_R) | 1u << (first + (now > 0.5f ? POINTS_L : FIST_L));
}

static void pose_at(Pose *p, float t) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0};
  static const float WALL = 0.42f, GROUND = 0.158f;  // How far ahead of him the wall is, and where an ankle is with its foot on the ground.
  const float strikes = ease(0, 0.1f, t) * (1 - ease(0.14f, 0.42f, t));  // His arm gives as he hits it, and pushes him back.
  const float turns = ease(0.3f, 0.62f, t), looks = ease(0.42f, 0.72f, t), says = ease(0.45f, 0.75f, t);
  const float wags = ease(0.7f, 0.85f, t) * (1 - ease(1.75f, 1.95f, t)) * sinf((t - 0.7f) * TAU * 2.6f), breath = sinf(t * TAU * 0.6f);
  memset(p->set, 0, sizeof p->set);
  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  const float left = mix(0.35f, 1.15f, turns);
  const Turn faces = around(Y, left), leans = around(X, 0.32f * strikes + 0.02f * breath * (1 - strikes));  // Towards the wall, however he has turned.
  // As high as his legs are long, so that they are straight once he has pushed himself back.
  const float leg = length(minus(rest_of(p, CALF_L), rest_of(p, THIGH_L))) + length(minus(rest_of(p, FOOT_L), rest_of(p, CALF_L)));
  const float high = GROUND + leg * 0.985f + rest_of(p, HIPS).y - rest_of(p, THIGH_L).y;
  p->place[HIPS] = point(0.12f, high - 0.07f * strikes, -0.12f + 0.1f * strikes);
  p->moved[HIPS] = times(leans, faces), p->set[HIPS] = 1;
  p->moved[SPINE] = times(leans, around(Y, left + 0.2f * turns)), p->moved[CHEST] = times(leans, around(Y, left + 0.4f * turns));
  const float over = left + 0.4f * turns + 1.05f * looks - 0.3f * (1 - looks);
  const Turn head = times(around(Y, over - 0.1f * wags), around(X, 0.1f * strikes - 0.12f * looks));
  p->moved[HEAD] = head, p->moved[NECK] = times(leans, around(Y, over - 0.5f * looks));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1;
    const int thigh = side ? THIGH_R : THIGH_L, calf = side ? CALF_R : CALF_L, foot = side ? FOOT_R : FOOT_L, toe = side ? TOE_R : TOE_L;
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L, wrist = side ? WRIST_R : WRIST_L;
    // His feet turn with him in a step each.
    const float steps = side ? ease(0.28f, 0.46f, t) : ease(0.42f, 0.62f, t);
    const Turn stands = around(Y, mix(0.35f, 1.15f, steps) + 0.3f * out);
    Point there = turned(around(Y, mix(0.35f, 1.15f, steps)), point(0.075f * out, 0, side ? -0.01f : 0.03f));
    there.x += 0.12f, there.y = GROUND + 0.05f * sinf(steps * TAU / 2), there.z -= 0.12f;
    reach(p, thigh, calf, foot, there, turned(stands, point(0, 0.05f, 1)));
    p->moved[foot] = p->moved[toe] = stands, p->set[foot] = p->set[toe] = 1;

    p->moved[shoulder] = p->moved[CHEST], p->set[shoulder] = 1;
    follow(p, shoulder), follow(p, arm);
    Point to, along, thumb, elbow;
    if (side) {  // On the wall, flat and with the fingers up.
      to = point(-0.38f, 0.56f - 0.03f * strikes, WALL), along = point(-0.1f, 1, 0.12f), thumb = point(1, 0.1f, 0), elbow = point(-0.7f, -0.7f, 0);
    } else {  // Down at his side, and then up beside his face.
      const Point down = plus(p->place[arm], turned(p->moved[CHEST], point(0.14f, -0.2f, 0.02f)), 1), up = plus(p->place[arm], point(0.27f + 0.02f * wags, 0.1f, -0.12f), 1);
      to = between(down, up, says);
      along = between(turned(p->moved[CHEST], point(0.2f, -1, 0.15f)), point(0.15f + 0.42f * wags, 1, -0.08f), says);
      thumb = between(turned(p->moved[CHEST], point(0, 0.2f, 1)), point(1, -0.15f - 0.42f * wags, 0.1f), says), elbow = between(turned(p->moved[CHEST], point(0.8f, -0.3f, -0.6f)), point(0.5f, -1, -0.2f), says);
    }
    reach(p, arm, forearm, hand, to, unit(elbow));
    p->moved[hand] = hand_turn(minus(rest_of(p, hand), rest_of(p, forearm)), along, thumb), p->set[hand] = 1;
    p->moved[wrist] = p->moved[hand], p->set[wrist] = 1;
  }
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

void super_wall_pose(uint32_t model) {
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  if (now < 0) return;
  uint32_t games = read_word(model + MODEL_POSE), nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(games) || !in_memory(nodes)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  pose_at(&pose, now);
  const float part = ease(-0.05f, 0.07f, now) * (1 - ease(SUPER_WALL_LETS_GO - 0.05f, SUPER_WALL_SECONDS, now));
  for (int bone = HIPS; bone < BONES; bone++) {
    float to[FLOATS], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;  // The game's own.
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4) + to[i];
    pose_goes_to(games, bone, place, to + 3, part), pose_size_goes_to(games, bone, 0, part);
  }
}
