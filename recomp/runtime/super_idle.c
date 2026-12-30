// What Super Sonic does when he stands still for a while (super_idle.h). In the game Sonic stretches, or lies down for a rest.
// These are the port's own, and nothing of them is from any game's files. He turns to the camera and does one of three: he
// crosses his arms and floats off the ground until he is moved, with his eyes closed now and then; he bends over his fists until his energy bursts out
// of him; or he looks at his fist, then at the player, smiles, and says no with a finger and his head. Which one is left to chance, but never the
// same one twice in a row.
#include "super_idle.h"

#include <stdlib.h>
#include <time.h>

#include "model_pose.h"
#include "modern_face.h"
#include "modern_kick.h"
#include "own_pose.h"
#include "super_arms.h"

enum { INVINCIBLE, POWER, ARROGANT, KINDS, WAITS = KINDS, FLOATS = 7, STANDS = 0, FIRST_REST = 176, LAST_REST = 184 };  // The game's numbers for his movements: what Sonic does as he waits are these, and after them is a fall.
static const float LENGTH[] = {1e9f, 4.4f, 6.2f}, BURSTS = 1.7f, COMES = 0.35f, GOES = 0.45f, LETS_GO = 0.12f, SOONEST = 4, LATEST = 7;
static int which = WAITS, last = WAITS, hands;
static float now, left = SOONEST, shown, rests, breath_at, facing, above, front;  // How high the camera is, and how much it is in front of him.

float super_idle_burst(void) { return which == POWER && shown > 0.5f && now >= BURSTS ? now - BURSTS : -1; }

// Legs under him as high as his hips are, or hanging when he is off the ground.
static void legs(Pose *p, Turn faces, float lifted, float apart) {
  static const float GROUND = 0.158f;
  for (int side = 0; side < 2; side++) {
    const float out = side ? -1 : 1;
    const int thigh = side ? THIGH_R : THIGH_L, calf = side ? CALF_R : CALF_L, foot = side ? FOOT_R : FOOT_L, toe = side ? TOE_R : TOE_L;
    Point there = turned(faces, point((0.075f + apart) * out, 0, side ? -0.02f - 0.05f * lifted : 0.03f));
    there.y = GROUND + lifted * (side ? 0.17f : 0.13f);
    const Turn stands = times(faces, around(point(0, 1, 0), (0.25f + apart) * out));
    reach(p, thigh, calf, foot, there, turned(stands, point(0, 0.05f, 1)));
    p->moved[foot] = p->moved[toe] = times(stands, around(point(1, 0, 0), 0.55f * lifted)), p->set[foot] = p->set[toe] = 1;
  }
}
// A hand from its shoulder, in lengths of the arm, out, up and ahead; and where its fingers point and its thumb is.
static void arm_to(Pose *p, int side, Point to, Point elbow, Point fingers, Point thumb) {
  const float out = side ? -1 : 1;
  const int shoulder = side ? SHOULDER_R : SHOULDER_L, arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L, wrist = side ? WRIST_R : WRIST_L;
  const Turn chest = p->moved[CHEST];
  to.x *= out, elbow.x *= out, fingers.x *= out, thumb.x *= out;
  p->moved[shoulder] = chest, p->set[shoulder] = 1;
  follow(p, shoulder), follow(p, arm);
  const float whole = length(minus(rest_of(p, forearm), rest_of(p, arm))) + length(minus(rest_of(p, hand), rest_of(p, forearm)));
  reach(p, arm, forearm, hand, plus(p->place[arm], turned(chest, to), whole), turned(chest, unit(elbow)));
  p->moved[hand] = hand_turn(minus(rest_of(p, hand), rest_of(p, forearm)), turned(chest, fingers), turned(chest, thumb)), p->set[hand] = 1;
  p->moved[wrist] = p->moved[hand], p->set[wrist] = 1;
}

// He stays off the ground until he is moved, and lowers his head and closes his eyes every so often.
static float moment(float t) { return t < 9 ? t : 1 + fmodf(t - 1, 8); }
static void pose_at(Pose *p, int kind, float t, float yaw) {
  const Point X = {1, 0, 0}, Y = {0, 1, 0};
  const float breath = sinf(breath_at * TAU * 0.4f);
  float turns = 0, lifted = 0, low = 0, over = 0.02f, apart = 0, chest = 0.02f * breath, nods = 0, looks = 0, crosses = 0;
  Point to = point(0.62f, -0.34f + 0.025f * breath, 0.3f), fingers = point(-0.25f, 0.3f, 1), thumb = point(-0.25f, 1, 0.1f), elbow = point(0.7f, -0.9f, -0.5f);
  Point rest_to = to, rest_fingers = fingers, rest_thumb = thumb, rest_elbow = elbow;  // His left arm, when it does something else.
  if (kind == INVINCIBLE) {
    const float m = moment(t);
    turns = ease(0, 0.7f, t);
    lifted = ease(0.5f, 1.4f, t) * (1 + 0.12f * sinf(t * 2.4f));
    crosses = ease(0.15f, 0.8f, t);
    nods = 0.2f * ease(1.9f, 2.3f, m) * (1 - ease(3.1f, 3.5f, m)) - 0.08f * ease(3.2f, 3.7f, m) * (1 - ease(4.6f, 5, m));
  } else if (kind == POWER) {
    const float gathers = ease(0.2f, 0.9f, t) * (1 - ease(BURSTS - 0.05f, BURSTS + 0.1f, t)), opens = ease(BURSTS - 0.05f, BURSTS + 0.12f, t) * (1 - ease(3.3f, 4.1f, t));
    const float shakes = ease(0.7f, BURSTS, t) * gathers;
    turns = ease(0, 0.7f, t) * (1 - ease(3.7f, 4.3f, t));
    low = 0.1f * gathers + 0.03f * opens, over = 0.02f + 0.45f * gathers - 0.1f * opens, apart = 0.05f * fmaxf(gathers, opens);
    chest = 0.3f * gathers - 0.2f * opens, nods = 0.1f * gathers - 0.12f * opens;
    to = between(between(to, point(0.44f, -0.14f, 0.36f), gathers), point(0.66f, 0.02f, 0.16f), opens);
    to.x += 0.02f * shakes * sinf(t * 75), to.y += 0.02f * shakes * sinf(t * 61);
    // His elbows down and his fists up, with their backs to the player.
    fingers = between(fingers, point(0.1f, 1, 0.12f), fmaxf(gathers, opens)), thumb = between(thumb, point(1, 0, -0.25f), fmaxf(gathers, opens));
    elbow = between(elbow, point(0.35f, -1, -0.1f), fmaxf(gathers, opens));
  } else if (kind == ARROGANT) {
    // His right fist before his eyes; then his face to the player, and a finger and his head that say no.
    const float hold = ease(0.25f, 0.85f, t) * (1 - ease(5.2f, 5.75f, t)), sees = hold * (1 - ease(2.2f, 2.6f, t)), says = ease(2.75f, 3.1f, t) * (1 - ease(5.1f, 5.5f, t));
    const float wags = ease(3.05f, 3.3f, t) * (1 - ease(4.75f, 5, t)) * sinf((t - 3.05f) * TAU * 1.6f), grips = ease(1.15f, 1.35f, t) * (1 - ease(1.7f, 2.1f, t)), rolls = says * TAU / 2;
    turns = ease(0, 0.7f, t) * (1 - ease(5.3f, 5.9f, t));
    rest_to = between(to, point(0.34f, -0.86f, 0.06f), hold), rest_fingers = between(fingers, point(0.1f, -1, 0.2f), hold), rest_thumb = between(thumb, point(-0.3f, 0.2f, 1), hold), rest_elbow = between(elbow, point(1, -0.2f, -0.7f), hold);
    to = between(to, between(point(0.34f, -0.24f + 0.03f * grips, 0.56f - 0.05f * grips), point(0.84f + 0.05f * wags, 0, 0.26f), says), hold);
    fingers = between(fingers, point(0.42f * wags - 0.1f * sees, 1, 0.1f), hold), elbow = between(elbow, point(0.6f, -1, -0.1f), hold);
    // His palm to himself, and then to the player.
    thumb = between(thumb, point(cosf(rolls), 0.42f * wags, -sinf(rolls)), hold);
    over -= 0.05f * says, chest += 0.05f * sees - 0.08f * says;
    nods = 0.3f * sees + 0.05f * grips - 0.06f * says, looks = -0.42f * sees + 0.34f * wags;
  }
  nods -= above * fmaxf(turns, front);  // His face goes to the camera, or his brow covers his eyes.
  memset(p->set, 0, sizeof p->set);
  for (int i = 0; i < 2; i++) p->moved[i] = around(Y, 0), p->place[i] = rest_of(p, i), p->set[i] = 1;
  const Turn faces = around(Y, yaw * turns);
  const float leg = length(minus(rest_of(p, CALF_L), rest_of(p, THIGH_L))) + length(minus(rest_of(p, FOOT_L), rest_of(p, CALF_L)));
  p->place[HIPS] = point(0, 0.158f + leg * 0.985f + rest_of(p, HIPS).y - rest_of(p, THIGH_L).y - low + 0.17f * lifted + 0.003f * breath, 0);
  p->place[HIPS] = plus(p->place[HIPS], turned(faces, point(0, 0, -0.25f * over)), 1);
  p->moved[HIPS] = times(faces, around(X, over)), p->set[HIPS] = 1;
  p->moved[SPINE] = times(faces, around(X, over + chest * 0.5f)), p->moved[CHEST] = times(faces, around(X, over + chest));
  p->moved[HEAD] = times(faces, times(around(Y, looks), around(X, nods))), p->moved[NECK] = times(faces, times(around(Y, looks * 0.5f), around(X, (over + chest + nods) * 0.5f)));
  p->set[SPINE] = p->set[CHEST] = p->set[NECK] = p->set[HEAD] = 1;
  for (int bone = SPINE; bone <= HEAD; bone++) follow(p, bone);
  legs(p, faces, lifted, apart);
  if (kind == ARROGANT) arm_to(p, 0, rest_to, rest_elbow, rest_fingers, rest_thumb), arm_to(p, 1, to, elbow, fingers, thumb);
  else for (int side = 0; side < 2; side++) arm_to(p, side, to, elbow, fingers, thumb);
  if (crosses > 0) {
    static Pose other;
    other = *p, super_arms_crossed(&other, breath);
    for (int side = 0; side < 2; side++) {
      // His hands go to where they are when his arms are crossed, and his arms with them.
      const int arm = side ? ARM_R : ARM_L, forearm = side ? FOREARM_R : FOREARM_L, hand = side ? HAND_R : HAND_L, wrist = side ? WRIST_R : WRIST_L;
      follow(p, hand), follow(&other, hand);
      Point way = between(p->place[hand], other.place[hand], crosses);
      way = plus(way, turned(p->moved[CHEST], point(0, 0, 0.12f)), sinf(crosses * TAU / 2));
      float from[4], goes[4], q[4];
      to_quaternion(p->moved[hand], from), to_quaternion(other.moved[hand], goes), mix_turns(from, goes, crosses, q);
      reach(p, arm, forearm, hand, way, turned(p->moved[CHEST], unit(point(side ? -1 : 1, -0.6f, 0.1f))));
      p->moved[hand] = (Turn){{{1 - 2 * (q[1] * q[1] + q[2] * q[2]), 2 * (q[0] * q[1] - q[2] * q[3]), 2 * (q[0] * q[2] + q[1] * q[3])}, {2 * (q[0] * q[1] + q[2] * q[3]), 1 - 2 * (q[0] * q[0] + q[2] * q[2]), 2 * (q[1] * q[2] - q[0] * q[3])}, {2 * (q[0] * q[2] - q[1] * q[3]), 2 * (q[1] * q[2] + q[0] * q[3]), 1 - 2 * (q[0] * q[0] + q[1] * q[1])}}};
      p->moved[wrist] = p->moved[hand];
    }
  }
  static const int with[][2] = {{SOCKS_L, CALF_L}, {SOCKS_R, CALF_R}, {KNEE_L, THIGH_L}, {KNEE_R, THIGH_R}, {ELBOW_L, ARM_L}, {ELBOW_R, ARM_R}};
  for (unsigned i = 0; i < sizeof with / sizeof *with; i++) p->moved[with[i][0]] = p->moved[with[i][1]], p->set[with[i][0]] = 1;
}

static void show(uint32_t games, uint32_t nodes, int kind, float t, float part, int first, int last_bone) {
  static OwnKickBone bones[BONES];
  static uint32_t bones_of;
  static Pose pose;
  if (!(part > 0)) return;
  if (bones_of != nodes) modern_kick_rest(nodes, bones), bones_of = nodes;
  pose.rest = bones;
  pose_at(&pose, kind, t, facing);
  for (int bone = first; bone <= last_bone; bone++) {
    float to[FLOATS], place[3];
    seen_from_parent(&pose, bone, to);
    if (to[3] == 0 && to[4] == 0 && to[5] == 0 && to[6] == 0) continue;  // The game's own.
    for (uint32_t i = 0; i < 3; i++) place[i] = read_float(nodes + (uint32_t)bone * NODE_BYTES + NODE_PLACE + i * 4) + to[i];
    pose_goes_to(games, bone, place, to + 3, part), pose_size_goes_to(games, bone, 0, part);
  }
}

void super_idle_pose(uint32_t model, float seconds, int his) {
  static int seeded;
  const uint32_t plays = read_word(model + MODEL_MOVEMENT);
  const int resting = plays >= FIRST_REST && plays <= LAST_REST, stands = his && (plays == STANDS || resting);
  if (!(seconds > 0) || seconds > 0.1f) seconds = 0;
  if (!seeded) seeded = 1, srand((unsigned)time(0));
  breath_at += seconds, breath_at -= breath_at > 100 ? 100 : 0;
  rests = towards(rests, (float)(stands && resting), seconds / (stands ? COMES : LETS_GO));
  const float high = fmaxf(-0.3f, fminf(0.6f, modern_face_camera_above()));
  above = front > 0 || which != WAITS ? towards(above, high, seconds * 1.2f) : high;
  front = towards(front, stands ? ease(0.3f, 0.8f, cosf(modern_face_camera())) : 0, seconds / (stands ? COMES : LETS_GO));
  if (!stands) {
    left = SOONEST;
    shown = towards(shown, 0, seconds / LETS_GO);
    if (!(shown > 0)) which = WAITS;
  } else if (which == WAITS) {
    if ((left -= seconds) <= 0) {
      do which = rand() % KINDS; while (which == last);
      last = which, now = 0, shown = 0, facing = modern_face_camera();
    }
  } else {
    now += seconds;
    const int ends = now > LENGTH[which] - GOES;
    shown = towards(shown, (float)!ends, seconds / (ends ? GOES : COMES));
    if (now >= LENGTH[which]) which = WAITS, left = SOONEST + (LATEST - SOONEST) * (float)rand() / (float)RAND_MAX;
  }
  hands = stands && (which != WAITS || resting) ? 2 : 0;
  if (which == INVINCIBLE && moment(now) > 2.05f && moment(now) < 3.2f) modern_face_eyes_closed();
  if (which == ARROGANT && now > 2.5f && now < 5.6f) modern_face_smiles();
  if (which == ARROGANT) modern_face_mouth_stays();  // He shakes his head.
  const uint32_t games = read_word(model + MODEL_POSE), object = read_word(model + MODEL_NODES), nodes = in_memory(object) ? read_word(object + NODES_LIST) : 0;
  if (!in_memory(games) || !in_memory(nodes)) return;
  if (!resting) show(games, nodes, WAITS, 0, front * front * (3 - 2 * front), NECK, HEAD);
  show(games, nodes, WAITS, 0, rests * rests * (3 - 2 * rests), HIPS, BONES - 1);
  if (which != WAITS) show(games, nodes, which, now, shown * shown * (3 - 2 * shown), HIPS, BONES - 1);
}

uint32_t super_idle_hands(uint32_t shapes, uint32_t first) {
  enum { CLOSED = 5, POINTS = 7 };  // A bit for the left hand, and the next for the right.
  if (hands <= 0 || first > 20) return shapes;
  hands--;
  const int points = which == ARROGANT && now > 2.85f && now < 5.25f;
  return (shapes & ~(0xfffu << (first + 1))) | 1u << (first + CLOSED) | 1u << (first + 1 + (points ? POINTS : CLOSED));
}
