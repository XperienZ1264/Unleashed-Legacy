// Super Sonic's flight (super_flight.h): from the speed at which the modern Sonic dashes on, he
// leaves the ground a little and flies along it, lying forward, with his arms back and a knee
// bent. In his boost he goes as the game's own Super Sonic flies at Dark Gaia's eye. He leans as he turns.
// That one's movement is read from the player's disc. Still on his feet, he holds his closed fists
// at his sides.
//
// Only how he looks changes: the game still has him running on the ground, at the same speed and
// with the same collisions. Which of its movements it plays says when he flies, so he comes down
// by himself as he slows, brakes, jumps or does anything else.
//
// It is worked out each frame from the model's own skeleton (own_pose.h), and written over the
// game's pose, a little of it at first and at the end.
#include "super_flight.h"

#include <stdlib.h>

#include "model_pose.h"
#include "modern_face.h"
#include "modern_kick.h"
#include "movement_file.h"
#include "own_pose.h"
#include "super_idle.h"
#include "super_victory.h"
#include "super_wall.h"
#include "pad_ps2.h"

enum { FLOATS = 7 };
// The game's numbers for his movements: each has its own to the left and to the right after it.
enum { STANDS = 0, DASH = 94, JET = 97, LAST_JET = 99, ON_WATER = 197, LAST_ON_WATER = 199 };
static const float RISES = 0.28f, COMES_DOWN = 0.18f, GIVES_WAY = 0.07f, LEANS = 0.22f, SWAYS_A_SECOND = 1.4f;
static const float GUARDS = 0.25f, STRIKES_A_SECOND = 3;  // His own movement goes around three times a second.

static void pose_at(Pose *p, const SuperFlight *flight, float boost) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0}, Z = {0, 0, 1};
  memset(p->set, 0, sizeof p->set);
  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  const float wave = sinf(flight->swaying * TAU), late = sinf(flight->swaying * TAU - 0.9f), calm = 1 - 0.6f * boost, lean = flight->leaning, much = fabsf(lean);
  Turn body = times(around(Y, 0.16f * lean), around(Z, -0.62f * lean));  // The side he turns to goes down.

  p->place[HIPS] = point(0, mix(0.42f, 0.37f, boost) + 0.05f * much + 0.016f * wave * calm, -0.03f);
  p->moved[HIPS] = times(body, around(X, mix(1.02f, 1.3f, boost) + 0.03f * late * calm)), p->set[HIPS] = 1;
  p->moved[SPINE] = times(body, around(X, mix(0.92f, 1.14f, boost)));
  p->moved[CHEST] = times(body, around(X, mix(0.8f, 0.98f, boost)));
  // His head looks ahead, and into the turn.
  Turn ahead = times(around(Y, 0.24f * lean), around(Z, -0.3f * lean));
  p->moved[NECK] = times(ahead, around(X, 0.42f)), p->moved[HEAD] = times(ahead, around(X, mix(0.08f, 0.16f, boost)));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);

  // The right leg goes straight behind him, and in the boost the left one does too. In a turn, the knee on its outside is the one bent.
  const float bent_left = (1 - boost) * mix(1, 0, fmaxf(0, lean)), bent_right = (1 - boost) * fmaxf(0, lean);
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1, bent = side ? bent_right : bent_left;
    const int thigh = side ? THIGH_R : THIGH_L, calf = side ? CALF_R : CALF_L, foot = side ? FOOT_R : FOOT_L, toe = side ? TOE_R : TOE_L;
    Point straight = point(0.075f * out, -0.035f + 0.018f * late * out * calm, -0.38f), folded = point(0.085f * out, -0.05f + 0.01f * late, -0.175f);
    reach(p, thigh, calf, foot, plus(p->place[HIPS], turned(body, between(straight, folded, bent)), 1), turned(body, unit(point(0.25f * out, -1, 0.7f))));
    p->moved[foot] = times(body, around(X, mix(2.0f, 1.75f, bent))), p->moved[toe] = times(body, around(X, mix(2.15f, 1.9f, bent)));
    p->set[foot] = p->set[toe] = 1;
  }

  // His arms go back along his sides with the elbows bent. They stay by him as he leans: never straight out.
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1, outside = fmaxf(0, -out * lean);
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L;
    p->moved[shoulder] = p->moved[CHEST], p->set[shoulder] = 1;
    follow(p, shoulder);
    follow(p, arm);
    const float whole = length(minus(rest_of(p, forearm), rest_of(p, arm))) + length(minus(rest_of(p, hand), rest_of(p, forearm)));
    Point way = unit(point((0.3f - 0.12f * outside) * out, mix(-0.3f, -0.16f, boost) - 0.12f * outside + 0.05f * late * calm, -1));
    reach(p, arm, forearm, hand, plus(p->place[arm], turned(body, way), whole * mix(0.8f, 0.86f, boost)), turned(body, unit(point(out, 0.6f, 0))));
    p->moved[hand] = p->moved[forearm], p->set[hand] = 1;
  }
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}, {WRIST_L, FOREARM_L}, {WRIST_R, FOREARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

// ---- The movement the game's own Super Sonic flies with.
typedef struct { uint8_t *file; uint32_t size; } Movement;
static Movement strikes;
static int fists;  // He stands: for how many more frames his hands are closed.
static void keep_movement(Movement *kept, const uint8_t *file, uint32_t size) {
  if (kept->file || !file || size < 256 || memcmp(file, "OPT", 3) || big32(file + MOVE_HEAD + MOVE_BONES) != BONES) return;
  kept->file = malloc(size);
  if (kept->file) memcpy(kept->file, file, kept->size = size);
}
void super_flight_learn(const uint8_t *boost, uint32_t boost_size) {
  keep_movement(&strikes, boost, boost_size);
}
// How a bone is turned on its parent, `part` of the way through a movement. Returns 0 when the movement doesn't turn it.
static int turn_in(const Movement *movement, int bone, float part, float *turn) {
  if (!movement->file) return 0;
  const uint32_t moved = big32(movement->file + MOVE_WAS_AT) - MOVE_HEAD, lists = big32(movement->file + MOVE_HEAD + MOVE_TURNS) - moved;
  if (lists > movement->size - BONES * 4) return 0;
  const uint32_t keys = big32(movement->file + lists + (uint32_t)bone * 4);
  if (!keys || keys - moved >= movement->size) return 0;
  return turn_at(movement->file + (keys - moved), movement->file + movement->size, part * (float)big16(movement->file + MOVE_HEAD + MOVE_LAST), turn);
}
static Turn turn_of(const float *q) {
  const float x = q[0], y = q[1], z = q[2], w = q[3];
  return (Turn){{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)}, {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)}, {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
}
static void turn_goes_to(uint32_t pose, int bone, const float *turn, float part) {
  float place[3];
  for (uint32_t i = 0; i < 3; i++) place[i] = read_float(pose + (uint32_t)bone * POSE_FLOATS * 4 + i * 4);
  pose_goes_to(pose, bone, place, turn, part);
}
// Over the pose of his flight, `part` of the other one's. There the game lays the whole model down as he goes up at the eye. Along
// the ground his hips are, about where his legs start, and only until his chest looks a little up: a quarter turn had him head down.
static const float LIES = 0.42f;
static void strike(const Pose *p, uint32_t games, float at, float lean, float part) {
  if (!strikes.file || !(part > 0)) return;
  for (int bone = HIPS; bone < BONES; bone++) {
    float turn[4] = {0, 0, 0, 1};
    if (!turn_in(&strikes, bone, at, turn)) continue;
    if (bone == HIPS) {
      const Turn above = rest_turn(&p->rest[p->rest[HIPS].parent]), side = times(around(point(0, 1, 0), 0.16f * lean), around(point(0, 0, 1), -0.62f * lean));
      to_quaternion(times(back(above), times(side, times(around(point(1, 0, 0), LIES), times(above, turn_of(turn))))), turn);
    }
    turn_goes_to(games, bone, turn, part);
    float size[3];
    sizes_at(strikes.file, strikes.size, bone, at * (float)big16(strikes.file + MOVE_HEAD + MOVE_LAST), size);
    pose_size_goes_to(games, bone, size, part);
  }
}
// Many of Sonic's movements make his arms longer, up to one and a half times as he brakes and twice as he lands on a wall, and with them the hands, which on Super
// Sonic look huge and with long fingers. In those where he holds on to nothing, his arms are as long as they are.
static void arms_as_they_are(SuperFlight *flight, uint32_t games, uint32_t movement, float seconds) {
  // By the game's numbers: not on a pulley, a rocket, a pole, a pillar or the sled.
  static const struct { uint32_t first, last; } free_ones[] = {{0, 26}, {37, 39}, {50, 50}, {52, 201}, {210, 218}};
  int loose = 0;
  for (unsigned i = 0; i < sizeof free_ones / sizeof *free_ones; i++) loose |= movement >= free_ones[i].first && movement <= free_ones[i].last;
  flight->arms = towards(flight->arms, (float)loose, seconds / 0.1f);
  if (!(flight->arms > 0)) return;
  for (int bone = SHOULDER_L; bone <= WRIST_R; bone++) pose_size_goes_to(games, bone, 0, flight->arms);
}
// On his feet: his fists closed and held up at his sides, with the elbows bent and out, and tighter as he breathes in.
static void fists_at(Pose *p, float at) {
  memset(p->set, 0, sizeof p->set);
  for (int bone = 0; bone <= CHEST; bone++) p->moved[bone] = around(point(0, 1, 0), 0), p->place[bone] = rest_of(p, bone), p->set[bone] = 1;
  const float breath = sinf(at * TAU);
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1;
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, elbow = side ? ELBOW_R : ELBOW_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L, wrist = side ? WRIST_R : WRIST_L;
    p->moved[shoulder] = around(point(0, 0, 1), 0), p->set[shoulder] = 1;
    follow(p, shoulder), follow(p, arm);
    const float whole = length(minus(rest_of(p, forearm), rest_of(p, arm))) + length(minus(rest_of(p, hand), rest_of(p, forearm)));
    reach(p, arm, forearm, hand, plus(p->place[arm], point(0.62f * out, -0.34f + 0.025f * breath, 0.3f), whole), unit(point(0.7f * out, -0.9f, -0.5f)));
    const Point along = unit(minus(rest_of(p, hand), rest_of(p, forearm)));
    p->moved[hand] = times(frame(turned(p->moved[forearm], along), unit(point(-0.25f * out, 1, 0.1f))), back(frame(along, point(0, 0, 1)))), p->set[hand] = 1;
    p->moved[wrist] = p->moved[hand], p->moved[elbow] = p->moved[arm], p->set[wrist] = p->set[elbow] = 1;
  }
}
void super_flight_stands(SuperFlight *flight, uint32_t model, float seconds, int his, float at) {
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  const int stands = his && read_word(model + MODEL_MOVEMENT) == STANDS;
  fists = stands ? 2 : 0;
  flight->guard = towards(flight->guard, (float)stands, seconds / GUARDS);
  const uint32_t games = read_word(model + MODEL_POSE);
  if (!(flight->guard > 0) || !in_memory(games)) return;
  const float part = flight->guard * flight->guard * (3 - 2 * flight->guard);
  uint32_t nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(nodes)) return;
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  fists_at(&pose, at);
  for (int bone = SHOULDER_L; bone <= WRIST_R; bone++) {
    float to[FLOATS];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;
    turn_goes_to(games, bone, to + 3, part), pose_size_goes_to(games, bone, 0, part);
  }
}

// The hands he shows: six pairs, a bit each, the third with its fists closed. The game opens his as he stands.
static uint32_t hands_of(uint32_t shown, uint32_t first) {
  const uint32_t at_wall = super_victory_hands(super_idle_hands(super_wall_hands(shown, first), first), first);
  if (at_wall != shown || fists <= 0 || first > 20) return at_wall;
  fists--;
  return (shown & ~(0xfffu << (first + 1))) | 3u << (first + 5);
}
// And his mouth, after them.
uint32_t super_sonic_hands(uint32_t shown, uint32_t first) { return modern_face_shown(hands_of(shown, first), first); }

static int flying;
int super_flight_on(void) { return flying; }
void super_flight_pose(SuperFlight *flight, uint32_t model, float seconds, int his, float boosting) {
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  const uint32_t movement = read_word(model + MODEL_MOVEMENT);
  const int kicks = modern_moves_kick_seconds() >= 0, on_water = movement >= ON_WATER && movement <= LAST_ON_WATER;  // There Sonic slides on his feet.
  const int flies = his && !kicks && ((movement >= DASH && movement <= LAST_JET) || on_water);
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  flying = flies;
  flight->flying = towards(flight->flying, (float)flies, seconds / (flies ? RISES : kicks ? GIVES_WAY : COMES_DOWN));
  if (his && in_memory(read_word(model + MODEL_POSE))) arms_as_they_are(flight, read_word(model + MODEL_POSE), movement, seconds);
  if (!(flight->flying > 0)) {
    flight->leaning = 0;
    return;
  }
  const uint32_t way = !flies ? 0 : on_water ? movement - ON_WATER : (movement - DASH) % (JET - DASH);
  flight->leaning = towards(flight->leaning, way == 1 ? 1 : way == 2 ? -1 : 0, seconds / LEANS);
  flight->swaying += seconds * SWAYS_A_SECOND * (1 + boosting);
  flight->swaying -= floorf(flight->swaying);
  flight->striking += seconds * STRIKES_A_SECOND;
  flight->striking -= floorf(flight->striking);

  uint32_t games = read_word(model + MODEL_POSE), nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(games) || !in_memory(nodes)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  SuperFlight smooth = *flight;
  smooth.leaning *= 1.5f - 0.5f * smooth.leaning * smooth.leaning;
  pose_at(&pose, &smooth, boosting);
  const float part = flight->flying * flight->flying * (3 - 2 * flight->flying);
  for (int bone = HIPS; bone < BONES; bone++) {
    float to[FLOATS], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;  // The game's own.
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4) + to[i];
    pose_goes_to(games, bone, place, to + 3, part);
    pose_size_goes_to(games, bone, 0, part);
  }
  strike(&pose, games, flight->striking, smooth.leaning, part * boosting * boosting * (3 - 2 * boosting));
}
