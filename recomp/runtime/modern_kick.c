// Sonic Unleashed's modern Sonic's low kick (modern_kick.h): how he moves and the trail his foot
// leaves. The Wii game has neither.
//
// The port has its own (own_kick.c). A player with the Xbox 360's disc can have that one instead:
// recomp/tools/x360_kick.py takes it from there and writes patada-moderna.bin beside the game, or
// where PATADA_MODERNA says; Super Sonic keeps the port's all the same. In it, for each 60th
// of a second and each of the Wii skeleton's bones: how far it is from its place at rest and
// how it is turned, seen from its parent bone (all zeros for a bone left to the game). Then the
// trail's picture and the flash's.
//
// The game works out each model's pose once a frame, as a list of 55 bones of ten floats: a
// place, a turn and a size. The kick is written over it, a little of it at first and at the end,
// so he goes smoothly from the game's movement to this one and back.
//
// The trail follows what the Xbox 360's effect file (sonic_sliding_kick) says: three quarters of
// a ring of two crossed ribbons, turning twice a second for half a second from a fifth of a
// second into the kick, with a flash at its head that leaves others behind.
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "guest_memory.h"
#include "gx.h"
#include "modern_kick.h"
#include "own_kick.h"
#include "super_sonic.h"
#include "pad_ps2.h"

enum { BONES = 55, FLOATS = 7, PICTURES = 2, POSE_FLOATS = 10, NODE_BYTES = 128, NODE_PLACE = 12, MODEL_NODES = 4, NODES_LIST = 48, MODEL_POSE = 232, NODE_PARENT = 6, NODE_TO_BONE = 48 };
static const float FRAMES_A_SECOND = 60, LENGTH = 0.8f, SPIN_LENGTH = 0.55f, BLEND_IN = 0.07f, BLEND_OUT = 0.13f;
static float *movement;  // [frame][bone][place 3, turn 4].
static uint32_t frames;
static int own;  // The port's, worked out from his skeleton once he is seen.
static uint32_t kicker_model;  // Whose pose the kick is written on.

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

static void use_own(void) {
  own = 1;
  for (int i = 0; i < PICTURES; i++) {
    int width, height;
    uint8_t *picture = i ? own_kick_flash(&width, &height) : own_kick_trail(&width, &height);
    if (picture) gx_extra_picture(i, width, height, picture);
    free(picture);
  }
  fprintf(stderr, "modern kick: the port's own\n");
}

static void load(void) {
  const char *path = getenv("PATADA_MODERNA");
  FILE *file = fopen(path && *path ? path : "patada-moderna.bin", "rb");
  if (!file) {
    use_own();
    return;
  }
  fseek(file, 0, SEEK_END);
  long size = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t *data = size > 16 ? malloc((size_t)size) : 0;
  int whole = data && fread(data, 1, (size_t)size, file) == (size_t)size && !memcmp(data, "PATADA01", 8) && little(data + 12) == BONES;
  fclose(file);
  uint32_t count = whole ? little(data + 8) : 0;
  size_t at = 16 + (size_t)count * BONES * FLOATS * 4;
  const uint8_t *picture[PICTURES] = {0};
  whole = whole && count > 1 && count < 1000;
  for (int i = 0; i < PICTURES && whole; i++) {
    whole = at + 8 <= (size_t)size && little(data + at) <= 1024 && little(data + at + 4) <= 1024;
    if (!whole) break;
    picture[i] = data + at;
    at += 8 + (size_t)little(data + at) * little(data + at + 4) * 4;
    whole = at <= (size_t)size;
  }
  if (!whole) {
    fprintf(stderr, "modern kick: patada-moderna.bin isn't what recomp/tools/x360_kick.py makes\n");
    free(data);
    use_own();
    return;
  }
  movement = malloc((size_t)count * BONES * FLOATS * 4);
  for (size_t i = 0; i < (size_t)count * BONES * FLOATS; i++) {
    union { uint32_t bits; float value; } word = {little(data + 16 + i * 4)};
    movement[i] = word.value;
  }
  frames = count;
  for (int i = 0; i < PICTURES; i++) gx_extra_picture(i, (int)little(picture[i]), (int)little(picture[i] + 4), picture[i] + 8);
  free(data);
  fprintf(stderr, "modern kick: the Xbox 360's, %u frames\n", frames);
}

int modern_kick_ready(void) {
  static int looked;
  if (!looked) looked = 1, load();
  return own || movement;
}

float modern_kick_length(void) { return modern_kick_ready() ? LENGTH : SPIN_LENGTH; }

// The skeleton at rest: each bone's parent, and its place and turn from the root, out of the matrix that takes the root to it.
void modern_kick_rest(uint32_t nodes, OwnKickBone *bones) {
  for (uint32_t bone = 0; bone < BONES; bone++) {
    uint32_t node = nodes + bone * NODE_BYTES;
    float m[3][4];
    for (uint32_t i = 0; i < 12; i++) m[i / 4][i % 4] = read_float(node + NODE_TO_BONE + i * 4);
    uint32_t parent = read_word(node + 4) & 0xffff;
    bones[bone].parent = parent < BONES ? (int)parent : -1;
    for (int r = 0; r < 3; r++) {
      bones[bone].place[r] = -(m[0][r] * m[0][3] + m[1][r] * m[1][3] + m[2][r] * m[2][3]);
      for (int c = 0; c < 3; c++) bones[bone].turn[r][c] = m[c][r];
    }
  }
}
static float *own_movement;
static uint32_t own_frames;
static void make_own(uint32_t nodes) {
  static OwnKickBone bones[BONES];
  modern_kick_rest(nodes, bones);
  own_movement = own_kick_movement(bones, &own_frames);
}

// Between two turns, by the shorter way. Turns are (x, y, z, w).
static void mix_turns(const float *a, const float *b, float t, float *out) {
  float along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], size = 0;
  for (int i = 0; i < 4; i++) out[i] = a[i] * (1 - t) + (along < 0 ? -b[i] : b[i]) * t, size += out[i] * out[i];
  size = size > 0 ? 1 / sqrtf(size) : 1;
  for (int i = 0; i < 4; i++) out[i] *= size;
}

void modern_kick_pose(uint32_t model) {
  if (!model || model != kicker_model) return;
  float seconds = modern_moves_kick_seconds();
  if (seconds < 0 || !modern_kick_ready()) {
    kicker_model = 0;
    return;
  }
  uint32_t pose = read_word(model + MODEL_POSE), nodes = read_word(model + MODEL_NODES);
  nodes = in_memory(nodes) ? read_word(nodes + NODES_LIST) : 0;
  if (!in_memory(pose) || !in_memory(nodes)) return;
  // Super Sonic always has the port's own.
  const int ports = own || super_sonic_shown();
  if (ports && !own_movement) make_own(nodes);
  const float *moves = ports ? own_movement : movement;
  const uint32_t count = ports ? own_frames : frames;
  if (!moves) return;
  float part = seconds < BLEND_IN ? seconds / BLEND_IN : seconds > LENGTH - BLEND_OUT ? (LENGTH - seconds) / BLEND_OUT : 1;
  part = part < 0 ? 0 : part * part * (3 - 2 * part);
  float at = seconds * FRAMES_A_SECOND;
  uint32_t frame = (uint32_t)at;
  if (frame > count - 2) frame = count - 2;
  float between = at - (float)frame > 1 ? 1 : at - (float)frame;
  for (uint32_t bone = 0; bone < BONES; bone++) {
    const float *now = moves + (frame * BONES + bone) * FLOATS, *next = now + BONES * FLOATS;
    if (now[3] == 0 && now[4] == 0 && now[5] == 0 && now[6] == 0) continue;  // The game's own.
    uint32_t entry = pose + bone * POSE_FLOATS * 4, rest = nodes + bone * NODE_BYTES + NODE_PLACE;
    float turn[4], mine[4], games[4];
    for (uint32_t i = 0; i < 3; i++) {
      float place = read_float(rest + i * 4) + now[i] + (next[i] - now[i]) * between, was = read_float(entry + i * 4);
      write_float(entry + i * 4, was + (place - was) * part);
    }
    for (uint32_t i = 0; i < 4; i++) games[i] = read_float(entry + 12 + i * 4);
    mix_turns(now + 3, next + 3, between, mine);
    mix_turns(games, mine, part, turn);
    for (uint32_t i = 0; i < 4; i++) write_float(entry + 12 + i * 4, turn[i]);
  }
}

// --- The trail.
enum { RIBBON_PIECES = 24, FLASHES = 30, CORNERS = 6, PICTURE_TRAIL = 0, PICTURE_FLASH = 1 };
static const float TRAIL_FROM = 0.2f, TRAIL_SECONDS = 0.5f, TRAIL_RISE = 0.1f, TRAIL_FADES = 0.4f, TRAIL_HEIGHT = 0.15f, TURNS_A_SECOND = 2;
static const float FLASH_SECONDS = 0.2f, FLASH_RISE = 0.05f, FLASH_AROUND = 0.85f, FLASH_NEARER = 0.6f;
static const float TAU = 6.2831853f;

typedef struct { float row[3][4]; } Matrix;
static Matrix read_matrix(uint32_t address) {
  Matrix m;
  for (uint32_t i = 0; i < 12; i++) m.row[i / 4][i % 4] = read_float(address + i * 4);
  return m;
}
static void move(const Matrix *m, const float *p, float *out) {
  for (int i = 0; i < 3; i++) out[i] = m->row[i][0] * p[0] + m->row[i][1] * p[1] + m->row[i][2] * p[2] + m->row[i][3];
}
static void put(Vertex *v, const float *place, float s, float t, float red, float green, float blue, float alpha) {
  memset(v, 0, sizeof *v);
  memcpy(v->position, place, sizeof v->position);
  v->uv[0][0] = s, v->uv[0][1] = t;
  v->color[0][0] = red, v->color[0][1] = green, v->color[0][2] = blue, v->color[0][3] = alpha;
}

// Where the trail's head is, around him, and so where each flash was left.
static float head_at(float seconds) { return TAU * (0.5f - TURNS_A_SECOND * seconds); }

static void draw_trail(const Matrix *world, const Matrix *view, float seconds) {
  static Vertex vertices[(2 * RIBBON_PIECES > FLASHES ? 2 * RIBBON_PIECES : FLASHES) * CORNERS];
  static const int corner[CORNERS][2] = {{0, 0}, {1, 0}, {1, 1}, {0, 0}, {1, 1}, {0, 1}};
  int count = 0;
  if (seconds < TRAIL_SECONDS) {
    float alpha = seconds < TRAIL_RISE ? seconds / TRAIL_RISE : seconds > TRAIL_FADES ? (TRAIL_SECONDS - seconds) / (TRAIL_SECONDS - TRAIL_FADES) : 1;
    // One ribbon lies flat, from 0.68 to 1 metre from him. The other stands across its middle.
    static const float around[2][2] = {{0.68f, 1.0f}, {0.85f, 0.85f}}, high[2][2] = {{0, 0}, {0.137f * 0.75f, -0.137f * 0.75f}};
    for (int ribbon = 0; ribbon < 2; ribbon++) {
      for (int piece = 0; piece < RIBBON_PIECES; piece++) {
        for (int i = 0; i < CORNERS; i++) {
          float along = (float)(piece + corner[i][0]) / RIBBON_PIECES, angle = head_at(seconds) + along * TAU * 0.75f;
          float r = around[ribbon][corner[i][1]], place[3] = {cosf(angle) * r, TRAIL_HEIGHT + high[ribbon][corner[i][1]], sinf(angle) * r}, there[3], seen[3];
          move(world, place, there);
          move(view, there, seen);
          put(&vertices[count++], seen, along * 0.93f, (float)corner[i][1], 1, 1, 1, alpha * fminf(along * 8, 1));  // Its head isn't cut straight.
        }
      }
    }
    gx_extra_draw(PICTURE_TRAIL, vertices, count);
  }
  count = 0;
  for (int flash = 0; flash < FLASHES; flash++) {
    float born = TRAIL_SECONDS * (float)flash / FLASHES, age = seconds - born;
    if (age < 0 || age >= FLASH_SECONDS) continue;
    float strength = age < FLASH_RISE ? age / FLASH_RISE : (FLASH_SECONDS - age) / (FLASH_SECONDS - FLASH_RISE);
    float angle = head_at(born), place[3] = {cosf(angle) * FLASH_AROUND, TRAIL_HEIGHT, sinf(angle) * FLASH_AROUND}, there[3], seen[3];
    move(world, place, there);
    move(view, there, seen);
    // Brought nearer to the camera, and as much smaller, it looks the same but the ground doesn't cut it.
    float away = sqrtf(seen[0] * seen[0] + seen[1] * seen[1] + seen[2] * seen[2]), nearer = away > 2 * FLASH_NEARER ? 1 - FLASH_NEARER / away : 0.5f;
    for (int i = 0; i < 3; i++) seen[i] *= nearer;
    float size = strength * nearer / 2, turned = (float)flash * 2.4f, c = cosf(turned) * size, s = sinf(turned) * size;  // Each its own way round.
    for (int i = 0; i < CORNERS; i++) {
      float x = corner[i][0] ? 1.0f : -1.0f, y = corner[i][1] ? 1.0f : -1.0f, at[3] = {seen[0] + x * c - y * s, seen[1] + x * s + y * c, seen[2]};
      put(&vertices[count++], at, (float)corner[i][0], (float)corner[i][1], 87 / 255.0f, 134 / 255.0f, 1, strength * 200 / 255);
    }
  }
  if (count) gx_extra_draw(PICTURE_FLASH, vertices, count);
}

void modern_kick_drawn(uint32_t sonic, uint32_t model, uint32_t world, uint32_t view) {
  if (!modern_moves_kicking(sonic) || !modern_kick_ready()) return;
  kicker_model = model;
  float seconds = modern_moves_kick_seconds() - TRAIL_FROM;
  if (seconds < 0 || !in_memory(world) || !in_memory(view)) return;
  Matrix to_world = read_matrix(world), to_view = read_matrix(view);
  draw_trail(&to_world, &to_view, seconds);
}
