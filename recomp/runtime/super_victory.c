// Super Sonic's victory (super_victory.h). In the game he only wins against Dark Gaia, with a
// movement of his own: he turns around in the air and ends with his arms crossed. The port's Super
// Sonic plays that one when he finishes a stage, where the game has Sonic's.
//
// The movement is read from the player's disc, as the rest of what he has. The game goes on with
// Sonic's three, one after another: the pose, a look at the results, and what he thinks of his
// rank. This one goes over all three from the beginning of the first, but for the last when the
// rank isn't the best: then it is one of the port's own (super_ranks.c). Against Dark Gaia there is
// no ground under him, so here he does it a little above it, and keeps floating at the end.
#include "super_victory.h"

#include <stdlib.h>

#include "model_pose.h"
#include "modern_kick.h"
#include "movement_file.h"
#include "own_pose.h"
#include "super_arms.h"
#include "super_ranks.h"

enum { VICTORY = 213, REACTION = 215, LAST = 217 };  // The game's numbers for Sonic's: the pose, the look, and his three reactions.
// The game plays Sonic's at twice the speed their files say, and its camera goes around him in that time.
static const float FRAMES_A_SECOND = 60, COMES = 0.25f, REACTS = 0.4f, OFF_GROUND = 0.17f, FLOATS = 0.02f, FLOATS_A_SECOND = 0.45f;
static float ease_in(float from, float to, float at) {
  const float t = fmaxf(0, fminf(1, (at - from) / (to - from)));
  return t * t * (3 - 2 * t);
}
static uint8_t *movement;
static uint32_t bytes;

void super_victory_learn(const uint8_t *file, uint32_t size) {
  if (movement || !file || size < 256 || memcmp(file, "OPT", 3) || big32(file + MOVE_HEAD + MOVE_BONES) != BONES) return;
  movement = malloc(size);
  if (movement) memcpy(movement, file, bytes = size);
}

// Where one of the file's lists has what a bone does, or 0 for nothing.
static const uint8_t *keys_of(uint32_t list, int bone) {
  const uint32_t moved = big32(movement + MOVE_WAS_AT) - MOVE_HEAD, lists = big32(movement + MOVE_HEAD + list) - moved;
  if (lists > bytes - BONES * 4) return 0;
  const uint32_t keys = big32(movement + lists + (uint32_t)bone * 4);
  return keys && keys - moved < bytes ? movement + (keys - moved) : 0;
}

// Where each hand is from its shoulder, in lengths of the arm (out, up and ahead), then to which side the elbow is, where the
// fingers point and where the thumb is. The left one goes over the right one.
static const float CROSSED[2][12] = {
  {-0.2f, -0.35f, 0.46f, 1, -0.5f, 0.1f, -1, 0.12f, -0.05f, 0, 1, 0.3f},
  {-0.2f, -0.5f, 0.35f, 1, -0.5f, 0.1f, -1, 0.05f, -0.05f, 0, 1, 0.3f},
};
// Where his model's bones are as it is posed now, down to his chest.
static void stands_as(Pose *p, uint32_t games) {
  Turn whole[BONES];
  for (int bone = 0; bone <= CHEST; bone++) {
    const uint32_t entry = games + (uint32_t)bone * POSE_FLOATS * 4;
    const int parent = p->rest[bone].parent;
    const Point there = point(read_float(entry), read_float(entry + 4), read_float(entry + 8));
    const float x = read_float(entry + 12), y = read_float(entry + 16), z = read_float(entry + 20), w = read_float(entry + 24);
    const Turn turn = {{{1 - 2 * (y * y + z * z), 2 * (x * y - z * w), 2 * (x * z + y * w)}, {2 * (x * y + z * w), 1 - 2 * (x * x + z * z), 2 * (y * z - x * w)}, {2 * (x * z - y * w), 2 * (y * z + x * w), 1 - 2 * (x * x + y * y)}}};
    whole[bone] = parent < 0 ? turn : times(whole[parent], turn);
    p->place[bone] = parent < 0 ? there : plus(p->place[parent], turned(whole[parent], there), 1);
    p->moved[bone] = times(whole[bone], back(rest_turn(&p->rest[bone]))), p->set[bone] = 1;
  }
}
void super_arms_crossed(Pose *pose, float breath) {
  const Turn chest = pose->moved[CHEST];
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1, *at = CROSSED[side];
    const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, elbow = side ? ELBOW_R : ELBOW_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L, wrist = side ? WRIST_R : WRIST_L;
    pose->moved[shoulder] = chest, pose->set[shoulder] = 1;
    follow(pose, shoulder), follow(pose, arm);
    const float whole = length(minus(rest_of(pose, forearm), rest_of(pose, arm))) + length(minus(rest_of(pose, hand), rest_of(pose, forearm)));
    reach(pose, arm, forearm, hand, plus(pose->place[arm], turned(chest, point(at[0] * out, at[1] + 0.02f * breath, at[2])), whole), turned(chest, unit(point(at[3] * out, at[4], at[5]))));
    pose->moved[hand] = hand_turn(minus(rest_of(pose, hand), rest_of(pose, forearm)), turned(chest, point(at[6] * out, at[7], at[8])), turned(chest, point(at[9] * out, at[10], at[11]))), pose->set[hand] = 1;
    pose->moved[wrist] = pose->moved[hand], pose->moved[elbow] = pose->moved[arm], pose->set[wrist] = pose->set[elbow] = 1;
  }
}
// His arms crossed. The movement does it by making them up to twice as long, for a view from far away: from here they look like
// sticks that come out of his gloves. These are as long as they are, with a hand on each arm.
static void cross_arms(uint32_t games, uint32_t nodes, float breath, float part) {
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  if (!(part > 0)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  memset(pose.set, 0, sizeof pose.set);
  stands_as(&pose, games);
  super_arms_crossed(&pose, breath);
  for (int bone = SHOULDER_L; bone <= WRIST_R; bone++) {
    float to[7], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4);
    pose_goes_to(games, bone, place, to + 3, part), pose_size_goes_to(games, bone, 0, part);
  }
}

static void win(const SuperVictory *victory, uint32_t model) {
  const uint32_t pose = read_word(model + MODEL_POSE), object = read_word(model + MODEL_NODES);
  const uint32_t nodes = in_memory(object) ? read_word(object + NODES_LIST) : 0;
  if (!in_memory(pose) || !in_memory(nodes)) return;
  const float frame = fminf(victory->seconds * FRAMES_A_SECOND, (float)big16(movement + MOVE_HEAD + MOVE_LAST));
  const float part = victory->shown * victory->shown * (3 - 2 * victory->shown);
  for (int bone = HIPS; bone < BONES; bone++) {
    float place[3], turn[4] = {0, 0, 0, 1};
    const uint8_t *turns = keys_of(MOVE_TURNS, bone);
    if (turns && !turn_at(turns, movement + bytes, frame, turn)) return;
    for (uint32_t axis = 0; axis < 3; axis++) {
      const uint8_t *places = keys_of(MOVE_PLACES + axis * 4, bone);
      if (!places || !place_at(places, movement + bytes, frame, &place[axis])) place[axis] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + axis * 4);
    }
    // In the middle of it he bends down, and is held a little higher so that his feet stay out of the ground.
    if (bone == HIPS) place[2] += OFF_GROUND + 0.07f * ease_in(0.75f, 1.5f, victory->seconds) * (1 - ease_in(2.5f, 3.25f, victory->seconds)) + FLOATS * sinf(victory->seconds * FLOATS_A_SECOND * 6.2831853f);
    float size[3];
    sizes_at(movement, bytes, bone, frame, size);
    pose_goes_to(pose, bone, place, turn, part);
    pose_size_goes_to(pose, bone, size, part);
  }
  cross_arms(pose, nodes, sinf(victory->seconds * 3), part * ease_in(2.25f, 2.95f, victory->seconds));
}

// The game picks the shape of his hands by the movement it believes he is in, Sonic's, which opens and closes them as he crosses
// his arms. His own stay closed all along.
static int hands;  // For how many more frames, as this isn't asked in the same place.
uint32_t super_victory_hands(uint32_t shown, uint32_t first) {
  enum { CLOSED = 5 };
  if (hands <= 0 || first > 20) return shown;
  hands--;
  return (shown & ~(0xfffu << (first + 1))) | 3u << (first + CLOSED);
}

static int rank = RANK_S;
void super_victory_rank(int shown) { rank = shown; }

void super_victory_pose(SuperVictory *victory, uint32_t model, float seconds, int his) {
  const uint32_t plays = read_word(model + MODEL_MOVEMENT);
  if (!his || plays < VICTORY || plays > LAST) {
    *victory = (SuperVictory){0};
    return;
  }
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  hands = 2;
  victory->shown = towards(victory->shown, 1, seconds / COMES), victory->seconds += seconds;
  if (plays >= REACTION && rank < RANK_S) victory->reaction = towards(victory->reaction, 1, seconds / REACTS), victory->since += seconds;
  if (movement && victory->reaction < 1) win(victory, model);
  if (victory->reaction > 0) super_rank_pose(model, rank, victory->since, victory->reaction * victory->reaction * (3 - 2 * victory->reaction));
}
