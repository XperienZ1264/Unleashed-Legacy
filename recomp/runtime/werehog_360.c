// EXPERIMENT for Sonic Unleashed (RSVE8P): "360test", the Werehog of the Xbox 360 version on the Wii's
// (werehog_360.h): how he stands, runs, jumps and is hurt, and above all how he fights.
//
// Everything is the player's own: recomp/tools/x360_werehog.py takes it from their Xbox 360 game and
// writes werehog-360.bin beside this one, or where WEREHOG_360 says. In it: movements, already turned
// for the Wii's skeleton; which one goes with each of the Wii's 169; and the blows, with which one
// follows which for each button. Without the file, or with another style, nothing here is done.
//
// The game goes on as ever. It decides when he hits, whom and how hard, and works out his pose for
// its own movement; this then writes another pose over it, bone by bone. For a blow, the button and
// the blow before say which one the Xbox 360 would give, and the Wii movement's time is made to run
// as fast or slow as makes both land at once and end when the next may follow. What is left of
// a blow after the game goes back to standing is let finish.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "guest_memory.h"
#include "gx.h"
#include "input.h"
#include "video_menu.h"
#include "werehog_360.h"

enum { BONES = 56, POSE_FLOATS = 12, BONE_BYTES = 18, HEAD = 24, CLIP_BYTES = 32, MAP_BYTES = 4, BLOW_BYTES = 156, TRAILS = 4 };
// In the game: the Werehog, his model in him, and in that Havok's pose, the movements' state and their number.
enum { WEREHOG = 0x8086ebf8u, MODEL = 2256, POSE = 48, PLACES = 4, MOTIONS = 64, NOW = 72, STEP = 132, MOTION_COUNT = 169,
       TIME = 8, FILE_OF = 28, SPEED = 52, LENGTH = 12 };
static const float METRE = 10;
enum { HIPS = 1, HAND_L = 22, HAND_R = 37 };
static const int8_t parents[BONES] = {-1, 0, 1, 2, 3, 4, 5, 5, 3, 8, 9, 9, 11, 11, 13, 13, 15, 15, 17, 17, 19, 19, 21, 3, 23, 24, 24, 26, 26, 28,
                                      28, 30, 30, 32, 32, 34, 34, 36, 37, 1, 39, 40, 41, 42, 43, 41, 1, 46, 47, 48, 49, 50, 48, 0, 0, 0};

typedef struct { float place[3], turn[4], size[3]; int own; } Bone;  // own: the game's, left alone.
typedef struct { const uint8_t *frames; int count; } Clip;
typedef struct { int limb; float from, to, size; } Trail;
typedef struct { char name[24]; int clip, next[6]; float key_from, key_to, wait, lands, ends, speed[3], first, middle; Trail trails[TRAILS]; float arrives; } Blow;
enum { NEXT_Y, NEXT_X };
enum { PICTURE = 2 };  // The trail's, among gx_extra.c's.

static uint8_t *file_bytes;
static Clip *clips;
static Blow *blows;
static const uint8_t *map;
static int clip_count, blow_count, map_count;

static uint32_t read_word(uint32_t address) {
  uint32_t word;
  memcpy(&word, GUEST_BASE + (address & 0x3fffffffu), 4);
  return __builtin_bswap32(word);
}
static float read_float(uint32_t address) {
  union { uint32_t bits; float value; } word = {read_word(address)};
  return word.value;
}
static void write_float(uint32_t address, float value) {
  union { float value; uint32_t bits; } word = {value};
  word.bits = __builtin_bswap32(word.bits);
  memcpy(GUEST_BASE + (address & 0x3fffffffu), &word.bits, 4);
}
static int in_memory(uint32_t address) { return (address >= 0x80000000u && address < 0x81800000u) || (address >= 0x90000000u && address < 0x94000000u); }
static uint32_t little(const uint8_t *p) { return p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }
static float little_float(const uint8_t *p) {
  union { uint32_t bits; float value; } word = {little(p)};
  return word.value;
}
static int little_short(const uint8_t *p) { return (int16_t)(p[0] | p[1] << 8); }

static int read_file(const uint8_t *data, size_t size) {
  if (size < HEAD || memcmp(data, "WERE3601", 8) || little(data + 8) != BONES) return 0;
  uint32_t many[3] = {little(data + 12), little(data + 16), little(data + 20)};
  if (many[0] > 1000 || many[1] > 1000 || many[2] > MOTION_COUNT) return 0;
  size_t at = HEAD, maps = at + many[0] * CLIP_BYTES, acts = maps + many[2] * MAP_BYTES, pictures = acts + many[1] * BLOW_BYTES, movements = pictures;
  if (movements > size) return 0;
  for (int i = 0; i < 1; i++) {
    if (movements + 8 > size || little(data + movements) > 1024 || little(data + movements + 4) > 1024) return 0;
    movements += 8 + (size_t)little(data + movements) * little(data + movements + 4) * 4;
  }
  if (movements > size) return 0;
  clips = calloc(many[0] + 1, sizeof *clips), blows = calloc(many[1] + 1, sizeof *blows);
  for (uint32_t i = 0; i < many[0]; i++) {
    const uint8_t *p = data + at + i * CLIP_BYTES;
    size_t from = movements + little(p + 28), count = little(p + 24);
    if (count < 2 || count > 1000 || from + count * BONES * BONE_BYTES > size) return 0;
    clips[i] = (Clip){data + from, (int)count};
  }
  for (uint32_t i = 0; i < many[1]; i++) {
    const uint8_t *p = data + acts + i * BLOW_BYTES;
    Blow *blow = &blows[i];
    memcpy(blow->name, p, sizeof blow->name - 1);
    blow->clip = (int)little(p + 24);
    if (blow->clip < 0 || blow->clip >= (int)many[0]) return 0;
    for (int k = 0; k < 6; k++) {
      blow->next[k] = (int)little(p + 28 + k * 4);
      if (blow->next[k] >= (int)many[1]) return 0;
    }
    float *numbers[] = {&blow->key_from, &blow->key_to, &blow->wait, &blow->lands, &blow->ends, blow->speed, blow->speed + 1, blow->speed + 2, &blow->first, &blow->middle};
    for (int k = 0; k < 10; k++) *numbers[k] = little_float(p + 52 + k * 4);
    for (int k = 0; k < TRAILS; k++) blow->trails[k] = (Trail){(int)little(p + 92 + k * 16), little_float(p + 96 + k * 16), little_float(p + 100 + k * 16), little_float(p + 104 + k * 16)};
  }
  for (uint32_t i = 0; i < many[2]; i++) if (little_short(data + maps + i * MAP_BYTES) >= (int)many[0]) return 0;
  gx_extra_picture(PICTURE, (int)little(data + pictures), (int)little(data + pictures + 4), data + pictures + 8);
  map = data + maps, clip_count = (int)many[0], blow_count = (int)many[1], map_count = (int)many[2];
  return 1;
}

static int ready(void) {
  static int looked;
  if (looked) return clip_count > 0;
  looked = 1;
  const char *path = getenv("WEREHOG_360");
  FILE *file = fopen(path && *path ? path : "werehog-360.bin", "rb");
  if (!file) {
    fprintf(stderr, "werehog 360: no werehog-360.bin (recomp/tools/x360_werehog.py makes it), so he moves as the original\n");
    return 0;
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  file_bytes = size > 0 ? malloc((size_t)size) : 0;
  int whole = file_bytes && fread(file_bytes, 1, (size_t)size, file) == (size_t)size && read_file(file_bytes, (size_t)size);
  fclose(file);
  if (whole) fprintf(stderr, "werehog 360: the Xbox 360's, %d movements and %d blows\n", clip_count, blow_count);
  else fprintf(stderr, "werehog 360: werehog-360.bin isn't what recomp/tools/x360_werehog.py makes, so he moves as the original\n");
  return whole;
}

// --- Turns, as (x, y, z, w).
static void times(const float *a, const float *b, float *out) {
  float r[4] = {a[3] * b[0] + b[3] * a[0] + a[1] * b[2] - a[2] * b[1], a[3] * b[1] - a[0] * b[2] + a[1] * b[3] + a[2] * b[0],
                a[3] * b[2] + a[0] * b[1] - a[1] * b[0] + a[2] * b[3], a[3] * b[3] - a[0] * b[0] - a[1] * b[1] - a[2] * b[2]};
  memcpy(out, r, sizeof r);
}
static void turned(const float *q, const float *v, float *out) {
  float t[3] = {2 * (q[1] * v[2] - q[2] * v[1]), 2 * (q[2] * v[0] - q[0] * v[2]), 2 * (q[0] * v[1] - q[1] * v[0])};
  float r[3] = {v[0] + q[3] * t[0] + q[1] * t[2] - q[2] * t[1], v[1] + q[3] * t[1] + q[2] * t[0] - q[0] * t[2], v[2] + q[3] * t[2] + q[0] * t[1] - q[1] * t[0]};
  memcpy(out, r, sizeof r);
}
static void mix_turns(const float *a, const float *b, float t, float *out) {
  float along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], size = 0;
  for (int i = 0; i < 4; i++) out[i] = a[i] * (1 - t) + (along < 0 ? -b[i] : b[i]) * t, size += out[i] * out[i];
  size = size > 0 ? 1 / sqrtf(size) : 1;
  for (int i = 0; i < 4; i++) out[i] *= size;
}
static void mix(const Bone *a, const Bone *b, float t, Bone *out) {
  float turn[4];
  mix_turns(a->turn, b->turn, t, turn);
  memcpy(out->turn, turn, sizeof turn);
  for (int i = 0; i < 3; i++) out->place[i] = a->place[i] + (b->place[i] - a->place[i]) * t, out->size[i] = a->size[i] + (b->size[i] - a->size[i]) * t;
}

static void bone_at(const uint8_t *p, Bone *bone) {
  for (int i = 0; i < 3; i++) bone->place[i] = (float)little_short(p + i * 2) / 8192, bone->size[i] = (float)p[14 + i] / 64;
  for (int i = 0; i < 4; i++) bone->turn[i] = (float)little_short(p + 6 + i * 2) / 32767;
  bone->own = !p[14];
}
static void clip_at(const Clip *clip, float frame, int round, const Bone *games, Bone *out) {
  int last = clip->count - 1;
  frame = round ? fmodf(frame, (float)last) : frame;
  frame = frame < 0 ? 0 : frame > (float)last ? (float)last : frame;
  int whole = (int)frame < last ? (int)frame : last - 1;
  for (int i = 0; i < BONES; i++) {
    Bone now, next;
    bone_at(clip->frames + ((size_t)whole * BONES + (size_t)i) * BONE_BYTES, &now);
    bone_at(clip->frames + ((size_t)(whole + 1) * BONES + (size_t)i) * BONE_BYTES, &next);
    if (now.own) out[i] = games[i];
    else mix(&now, &next, frame - (float)whole, &out[i]);
  }
}

// Havok's list has the file's order, with the three hair pieces' bones after the first, and goes in decimetres.
static uint32_t entry_of(uint32_t pose, uint32_t bone) { return pose + (!bone ? 0 : bone < 53 ? bone + 3 : bone - 52) * POSE_FLOATS * 4; }
static void read_pose(uint32_t pose, Bone *out) {
  for (uint32_t i = 0; i < BONES; i++) {
    uint32_t entry = entry_of(pose, i);
    for (uint32_t k = 0; k < 3; k++) out[i].place[k] = read_float(entry + k * 4) / METRE, out[i].size[k] = read_float(entry + 32 + k * 4);
    for (uint32_t k = 0; k < 4; k++) out[i].turn[k] = read_float(entry + 16 + k * 4);
  }
}
static void write_pose(uint32_t pose, const Bone *from) {
  for (uint32_t i = 0; i < BONES; i++) {
    uint32_t entry = entry_of(pose, i);
    for (uint32_t k = 0; k < 3; k++) write_float(entry + k * 4, from[i].place[k] * METRE), write_float(entry + 32 + k * 4, from[i].size[k]);
    for (uint32_t k = 0; k < 4; k++) write_float(entry + 16 + k * 4, from[i].turn[k]);
  }
}

// Where a bone is, from his feet.
static void place_of(const Bone *pose, int bone, float *out) {
  memcpy(out, pose[bone].place, 3 * sizeof(float));
  for (int up = parents[bone]; up >= 0; up = parents[up]) {
    turned(pose[up].turn, out, out);
    for (int i = 0; i < 3; i++) out[i] += pose[up].place[i];
  }
}

// What he hangs from is where the Wii's hands are, so those of the other pose go there.
static void keep_hands(const Bone *games, Bone *pose) {
  float away[3] = {0}, back[4] = {-pose[0].turn[0], -pose[0].turn[1], -pose[0].turn[2], pose[0].turn[3]};
  static const int hands[] = {HAND_L, HAND_R};
  for (int h = 0; h < 2; h++) {
    float was[3], is[3];
    place_of(games, hands[h], was), place_of(pose, hands[h], is);
    for (int i = 0; i < 3; i++) away[i] += (was[i] - is[i]) / 2;
  }
  turned(back, away, away);
  for (int i = 0; i < 3; i++) pose[HIPS].place[i] += away[i];
}

// --- Blows.
enum { FIRST_BLOW = 97, LAST_BLOW = 115, FIRST_AIR = 146, LAST_AIR = 149, DASH_BLOW = 155, DASH_AIR_BLOW = 11 };
static int is_air(int motion) { return motion >= FIRST_AIR && motion <= LAST_AIR; }
static int is_blow(int motion) { return (motion >= FIRST_BLOW && motion <= LAST_BLOW) || is_air(motion) || motion == DASH_BLOW || motion == DASH_AIR_BLOW; }
static int is_still(int motion) { return motion == 0 || motion == 116 || motion == 117; }

static int blow_called(const char *name) {
  for (int i = 0; i < blow_count; i++) if (!strcmp(blows[i].name, name)) return i;
  return -1;
}

// The Wii's game gives his model half the time that goes by, at 30 frames a second and at 60, and its
// movements are made for that. Here everything is in real seconds, as the Xbox 360's are.
static const float MODEL_SLOWER = 2;
static const float FRAMES_A_SECOND = 30, CHAIN_SECONDS = 0.5f, BLEND = 0.1f, BLOW_BLEND = 0.04f, TAIL_BLEND = 0.2f;
// When a blow of the Wii's lands, of its length: when its hands are furthest forward, seen in its poses.
static float lands_at(int motion) {
  if (motion == 107) return 0.55f;               // Both arms.
  if (motion >= 108 && motion <= 115) return 0.35f;  // The ones that end a combo.
  if (motion == 146 || motion == 147) return 0.30f;
  if (motion == 148 || motion == 149) return 0.58f;
  if (motion >= FIRST_BLOW && motion <= 106) return 0.35f;  // The flash is then, just after.
  return 0.4f;  // The dash's, not looked at.
}

static struct {
  uint32_t model;
  int motion, blow, last_blow, tail, clip, button;
  float time, clock, since_blow, blending, blend, frame;
  uint32_t buttons;
  Bone shown[BONES], from[BONES];
  int showing;
} he = {.blow = -1, .last_blow = -1};

static int next_blow(int motion) {
  int before = he.since_blow < CHAIN_SECONDS ? he.last_blow : -1, y = he.button == NEXT_Y;
  if (before >= 0 && blows[before].next[he.button] >= 0) return blows[before].next[he.button];
  if (motion == DASH_BLOW) return blow_called(y ? "Start_Dash_Run_YButtonDown" : "Start_Dash_Run_XButtonDown");
  if (motion == DASH_AIR_BLOW) return blow_called(y ? "Start_Dash_Air_YButtonDown" : "Start_Dash_Air_XButtonDown");
  if (is_air(motion)) return blow_called(y ? "Start_Air_YButtonDown" : "Start_Air_XButtonDown");
  return blow_called(y ? "Start_YButtonUP" : "Start_XButtonUP");
}

// A blow asked for during another. The game itself follows some with others, and then a new one starts
// without him standing in between: that is the one asked for, so it is forgotten.
enum { HITS = BUTTON_ONE | BUTTON_TWO | BUTTON_A };
static _Atomic int hitting, blows_begun, stood;  // A blow is under way; how many there have been; he has stood since the last.
static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}
uint32_t werehog_360_buttons(uint32_t buttons) {
  static const double KEPT = 0.6, OFF = 0.034, ON = 0.05;  // Seconds. The game sees it let go, then pressed.
  static uint32_t before, asked;
  static double asked_at, given_at;
  static int asked_in;
  uint32_t pressed = buttons & ~before & HITS;
  before = buttons;
  if (video_settings_werehog() != WEREHOG_360TEST) return asked = 0, buttons;
  double now = seconds_now();
  if (pressed) {
    asked = atomic_load(&hitting) ? pressed : 0;
    asked_at = now, given_at = 0, asked_in = atomic_load(&blows_begun);
  }
  if (!asked) return buttons;
  if (now - asked_at > KEPT || atomic_load(&blows_begun) != asked_in) return asked = 0, buttons;
  if (!atomic_load(&stood)) return buttons;
  if (!given_at) given_at = now;
  if (now - given_at > OFF + ON) return asked = 0, buttons;
  return now - given_at < OFF ? buttons & ~(uint32_t)HITS : buttons | asked;
}

enum { LIMBS = 4 };
static const int tips[LIMBS] = {HAND_R, HAND_L, 51, 44};

// When a blow lands: of the time it can, when a hand or a foot is nearly as far forward as it gets.
static float lands(Blow *blow) {
  static const float NEARLY = 0.95f;
  if (blow->arrives > 0) return blow->arrives;
  const Clip *clip = &clips[blow->clip];
  int first = blow->lands > 0 ? (int)blow->lands : 4, last = blow->ends > (float)first ? (int)blow->ends : first + 4;
  float reach[64], most = 0;
  if (last > first + 63) last = first + 63;
  if (last > clip->count - 1) last = clip->count - 1;
  for (int frame = first; frame <= last; frame++) {
    static const Bone nothing[BONES];
    Bone pose[BONES];
    float hips[3], tip[3];
    clip_at(clip, (float)frame, 0, nothing, pose);
    place_of(pose, HIPS, hips), reach[frame - first] = 0;
    for (int limb = 0; limb < LIMBS; limb++) {
      place_of(pose, tips[limb], tip);
      if (tip[2] - hips[2] > reach[frame - first]) reach[frame - first] = tip[2] - hips[2];
    }
    if (reach[frame - first] > most) most = reach[frame - first];
  }
  blow->arrives = (float)first;
  for (int frame = first; frame <= last; frame++) if (reach[frame - first] >= most * NEARLY) return blow->arrives = (float)frame;
  return blow->arrives;
}
static float over(Blow *blow) {
  float end = blow->key_to > 0 ? blow->key_to : blow->ends > 0 ? blow->ends + 4 : blow->wait, last = (float)(clips[blow->clip].count - 1);
  end = end < lands(blow) + 3 ? lands(blow) + 3 : end;
  return end < last ? end : last;
}

// How fast a blow goes. The Xbox 360 plays every one of them at 1.2 (AttackComboMotionScale in its code)
// times what his attack level gives, 0.85 at the first and 1 at the last, which is the one here; and
// then at the blow's own speed, which changes after its first and its middle frames.
static float pace(const Blow *blow, float frame) {
  static const float COMBO_SPEED = 1.2f;
  float own = blow->first > 0 && frame < blow->first ? blow->speed[0] : blow->middle > 0 && frame < blow->middle ? blow->speed[1] : blow->first > 0 || blow->middle > 0 ? blow->speed[2] : blow->speed[0];
  return FRAMES_A_SECOND * COMBO_SPEED * (own > 0 ? own : 1);
}
// The frame it is at some seconds after another, and how long it takes from one to the other.
static float frame_after(const Blow *blow, float frame, float seconds) {
  while (seconds > 0) {
    float whole = floorf(frame) + 1, takes = (whole - frame) / pace(blow, frame);
    if (takes >= seconds) return frame + seconds * pace(blow, frame);
    frame = whole, seconds -= takes;
  }
  return frame;
}
static float seconds_between(const Blow *blow, float from, float to) {
  float seconds = 0;
  while (from < to) {
    float whole = floorf(from) + 1;
    if (whole > to) whole = to;
    seconds += (whole - from) / pace(blow, from), from = whole;
  }
  return seconds;
}

// --- The trails. While a blow says so a limb leaves one: here where it has been, from his feet. What the
// Xbox 360 draws is a mesh around the fist with a flame's picture running along it, for a fifth of a second.
enum { POINTS = 32, CORNERS = 6 };
static const float TRAIL_SECONDS = 0.2f, HALF_WIDTH = 0.2f;
typedef struct { float at[3], age, size; int placed, joined; } Point;  // placed: already in the world. joined: goes on from the one before.
static struct { Point points[POINTS]; int count, going; } trails[LIMBS];

static void leave_trail(float step) {
  const Blow *blow = he.blow >= 0 && !he.tail ? &blows[he.blow] : 0;
  for (int limb = 0; limb < LIMBS; limb++) {
    float size = 0;
    for (int i = 0; blow && i < TRAILS; i++) {
      const Trail *t = &blow->trails[i];
      if (t->limb == limb && he.frame >= t->from && he.frame <= t->to) size = t->size;
    }
    int kept = 0;
    for (int i = 0; i < trails[limb].count; i++) {
      Point point = trails[limb].points[i];
      point.age += step;
      if (point.age < TRAIL_SECONDS) trails[limb].points[kept++] = point;
    }
    trails[limb].count = kept;
    if (size > 0) {
      if (kept == POINTS) memmove(trails[limb].points, trails[limb].points + 1, (size_t)--kept * sizeof(Point));
      Point *point = &trails[limb].points[kept];
      *point = (Point){.size = size, .joined = trails[limb].going && kept};
      place_of(he.shown, tips[limb], point->at);
      trails[limb].count = kept + 1;
    }
    trails[limb].going = size > 0;
  }
}

typedef struct { float row[3][4]; } Matrix;

static Matrix read_matrix(uint32_t address) {
  Matrix m;
  for (uint32_t i = 0; i < 12; i++) m.row[i / 4][i % 4] = read_float(address + i * 4);
  return m;
}
static void move(const Matrix *m, const float *p, float *out) {
  float r[3];
  for (int i = 0; i < 3; i++) r[i] = m->row[i][0] * p[0] + m->row[i][1] * p[1] + m->row[i][2] * p[2] + m->row[i][3];
  memcpy(out, r, sizeof r);
}

void werehog_360_drawn(uint32_t model, uint32_t pass, uint32_t layers, uint32_t world_at, uint32_t view) {
  enum { SOLID = 773, SCENE = 2 };  // For his shadow the layers are others.
  static Vertex vertices[LIMBS * POINTS * CORNERS];
  static const int corner[CORNERS][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  if (pass != SOLID || layers != SCENE || !he.showing || model != he.model || video_settings_werehog() != WEREHOG_360TEST || !in_memory(view) || !in_memory(world_at)) return;
  Matrix world = read_matrix(world_at), camera = read_matrix(view);
  int count = 0;
  for (int limb = 0; limb < LIMBS; limb++) {
    float seen[POINTS][3], side[POINTS][3];
    int points = trails[limb].count;
    for (int i = 0; i < points; i++) {
      Point *point = &trails[limb].points[i];
      if (!point->placed) move(&world, point->at, point->at), point->placed = 1;
      move(&camera, point->at, seen[i]);
    }
    for (int i = 0; i < points; i++) {  // Its width is across both the way it goes and the way it is looked at.
      int a = i && trails[limb].points[i].joined ? i - 1 : i, b = i + 1 < points && trails[limb].points[i + 1].joined ? i + 1 : i;
      float along[3], *eye = seen[i], size = 0;
      for (int k = 0; k < 3; k++) along[k] = seen[b][k] - seen[a][k];
      for (int k = 0; k < 3; k++) side[i][k] = along[(k + 1) % 3] * eye[(k + 2) % 3] - along[(k + 2) % 3] * eye[(k + 1) % 3], size += side[i][k] * side[i][k];
      size = size > 1e-12f ? HALF_WIDTH * trails[limb].points[i].size / sqrtf(size) : 0;
      for (int k = 0; k < 3; k++) side[i][k] *= size;
    }
    for (int i = 1; i < points; i++) {
      if (!trails[limb].points[i].joined) continue;
      for (int c = 0; c < CORNERS; c++) {
        int p = i - 1 + corner[c][0];
        float young = 1 - trails[limb].points[p].age / TRAIL_SECONDS, across = corner[c][1] ? 1.0f : -1.0f;
        Vertex *v = &vertices[count++];
        memset(v, 0, sizeof *v);
        for (int k = 0; k < 3; k++) v->position[k] = seen[p][k] + side[p][k] * across * (0.4f + 0.6f * young);
        v->uv[0][0] = trails[limb].points[p].age / TRAIL_SECONDS, v->uv[0][1] = (float)corner[c][1];
        v->color[0][0] = v->color[0][1] = v->color[0][2] = 1, v->color[0][3] = young;
      }
    }
  }
  if (count) gx_extra_draw(PICTURE, vertices, count);
}

void werehog_360_pose(uint32_t model) {
  if (video_settings_werehog() != WEREHOG_360TEST || !in_memory(read_word(WEREHOG)) || model != read_word(WEREHOG) + MODEL || !ready()) {
    if (model == he.model) he.showing = 0;
    return;
  }
  uint32_t motion = read_word(model + NOW), list = read_word(model + MOTIONS), pose = read_word(model + POSE);
  pose = in_memory(pose) ? read_word(pose + PLACES) : 0;
  if (motion >= MOTION_COUNT || !in_memory(list) || !in_memory(pose)) return;
  uint32_t state = read_word(list + motion * 4), file = in_memory(state) ? read_word(state + FILE_OF) : 0;
  file = in_memory(file) ? read_word(file) : 0;
  if (!in_memory(file)) return;
  float time = read_float(state + TIME), length = read_float(file + LENGTH), step = read_float(model + STEP) * MODEL_SLOWER;
  Bone games[BONES], target[BONES];
  read_pose(pose, games);
  if (!he.showing || he.model != model) {
    he.model = model, he.motion = -1, he.blow = he.last_blow = -1, he.showing = 1, he.since_blow = 1e6f;
    memcpy(he.shown, games, sizeof games);
  }
  uint32_t buttons = input_buttons(0), pressed = buttons & ~he.buttons;
  he.buttons = buttons;
  if (pressed & BUTTON_TWO) he.button = NEXT_X;  // Classic y is the left hand's button (pad_ps2.c), the Xbox's X.
  if (pressed & (BUTTON_A | BUTTON_ONE)) he.button = NEXT_Y;
  he.since_blow += step;

  int was = he.motion;
  if ((int)motion != was || (is_blow((int)motion) && time < he.time)) {
    he.motion = (int)motion;
    int clip = (int)motion < map_count ? little_short(map + motion * MAP_BYTES) : -1;
    if (is_blow((int)motion)) {
      he.blow = next_blow((int)motion);
      clip = he.blow >= 0 ? blows[he.blow].clip : -1;
      he.last_blow = he.blow, he.tail = 0;
      atomic_fetch_add(&blows_begun, 1);
    } else {
      he.tail = he.blow >= 0 && is_still((int)motion) && (is_still(was) ? he.tail : 1);
      if (!he.tail) he.blow = -1;
    }
    if (!he.tail && (clip != he.clip || is_blow((int)motion))) {
      memcpy(he.from, he.shown, sizeof he.from);
      he.blending = 0, he.blend = he.blow >= 0 ? BLOW_BLEND : BLEND, he.clip = clip, he.clock = 0;
    }
  }
  he.time = time;
  atomic_store(&hitting, is_blow((int)motion)), atomic_store(&stood, is_still((int)motion));

  const uint8_t *rule = map + ((int)motion < map_count ? motion : 1) * MAP_BYTES;
  if (he.tail) {
    const Blow *blow = &blows[he.blow];
    float end = blow->wait > 0 ? blow->wait : (float)(clips[blow->clip].count - 1);
    he.frame = frame_after(blow, he.frame, step);
    clip_at(&clips[blow->clip], he.frame, 0, games, target);
    if (he.frame >= end) {
      he.tail = 0, he.blow = -1;
      memcpy(he.from, he.shown, sizeof he.from);
      he.blending = 0, he.blend = TAIL_BLEND, he.clock = 0;
      he.clip = (int)motion < map_count ? little_short(map + motion * MAP_BYTES) : -1;
    }
  } else if (he.blow >= 0) {
    Blow *blow = &blows[he.blow];
    float land = lands(blow), end = over(blow), land_time = length * lands_at((int)motion);
    int before = time < land_time;
    float from = before ? 0 : land, seconds = seconds_between(blow, from, before ? land : end), its = before ? land_time : length - land_time;
    float speed = its / seconds;  // The Wii's time for each of the blow's.
    he.frame = frame_after(blow, from, (before ? time : time - land_time) / speed);
    speed *= MODEL_SLOWER;
    write_float(state + SPEED, speed < 0.3f ? 0.3f : speed > 8 ? 8 : speed);
    he.since_blow = 0;
    clip_at(&clips[blow->clip], he.frame, 0, games, target);
  } else if (he.clip >= 0) {
    he.clock += step;
    if (rule[2]) clip_at(&clips[he.clip], he.clock * FRAMES_A_SECOND, 1, games, target);
    else clip_at(&clips[he.clip], length > 0 ? time / length * (float)(clips[he.clip].count - 1) : 0, 0, games, target);
    if (rule[3]) keep_hands(games, target);
  } else {
    memcpy(target, games, sizeof target);
  }
  if (he.blending < he.blend) {
    he.blending += step;
    float part = he.blending >= he.blend ? 1 : he.blending / he.blend;
    part = part * part * (3 - 2 * part);
    for (int i = 0; i < BONES; i++) mix(&he.from[i], &target[i], part, &target[i]);
  }
  memcpy(he.shown, target, sizeof target);
  leave_trail(step);
  write_pose(pose, target);
}
