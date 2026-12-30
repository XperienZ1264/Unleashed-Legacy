// The pose of one of the game's models, for what the port writes over it (super_flight.c and
// super_victory.c). A model's pose has 10 numbers for each bone: its place and its turn, seen
// from its parent, and its size. Turns are (x, y, z, w).
#ifndef MODEL_POSE_H
#define MODEL_POSE_H
#include <math.h>
#include <stdint.h>
#include <string.h>

#include "guest_memory.h"

enum { POSE_FLOATS = 10, NODE_BYTES = 128, NODE_PLACE = 12, MODEL_NODES = 4, NODES_LIST = 48, MODEL_POSE = 232, MODEL_MOVEMENT = 280 };

static inline uint32_t read_word(uint32_t address) {
  uint32_t word;
  memcpy(&word, GUEST_BASE + (address & 0x3fffffffu), 4);
  return __builtin_bswap32(word);
}
static inline float read_float(uint32_t address) {
  union { uint32_t bits; float value; } word = {read_word(address)};
  return word.value;
}
static inline void write_float(uint32_t address, float value) {
  union { float value; uint32_t bits; } word = {value};
  word.bits = __builtin_bswap32(word.bits);
  memcpy(GUEST_BASE + (address & 0x3fffffffu), &word.bits, 4);
}
static inline int in_memory(uint32_t address) { return (address >= 0x80000000u && address < 0x81800000u) || (address >= 0x90000000u && address < 0x94000000u); }

static inline float mix(float a, float b, float t) { return a + (b - a) * t; }
static inline float towards(float now, float to, float step) { return now < to ? fminf(to, now + step) : fmaxf(to, now - step); }
// Between two turns, by the shorter way. Turns are (x, y, z, w).
static inline void mix_turns(const float *a, const float *b, float t, float *out) {
  float along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3], size = 0;
  for (int i = 0; i < 4; i++) out[i] = a[i] * (1 - t) + (along < 0 ? -b[i] : b[i]) * t, size += out[i] * out[i];
  size = size > 0 ? 1 / sqrtf(size) : 1;
  for (int i = 0; i < 4; i++) out[i] *= size;
}
// A part of a bone's pose, from 0 to 1, goes over to another place and turn.
static inline void pose_goes_to(uint32_t pose, int bone, const float *place, const float *turn, float part) {
  const uint32_t entry = pose + (uint32_t)bone * POSE_FLOATS * 4;
  float was[4], now[4];
  for (uint32_t i = 0; i < 3; i++) write_float(entry + i * 4, mix(read_float(entry + i * 4), place[i], part));
  for (uint32_t i = 0; i < 4; i++) was[i] = read_float(entry + 12 + i * 4);
  mix_turns(was, turn, part, now);
  for (uint32_t i = 0; i < 4; i++) write_float(entry + 12 + i * 4, now[i]);
}
// The same for its size. Many of Sonic's movements make an arm or a hand longer or shorter for how it is turned in them, so
// whoever turns it another way sets that too.
static inline void pose_size_goes_to(uint32_t pose, int bone, const float *size, float part) {
  const uint32_t entry = pose + (uint32_t)bone * POSE_FLOATS * 4 + 28;
  for (uint32_t i = 0; i < 3; i++) write_float(entry + i * 4, mix(read_float(entry + i * 4), size ? size[i] : 1, part));
}
#endif
