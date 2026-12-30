// A movement's file, as the game has it on the disc (.gom): what is needed to read a bone's turn
// and place at a frame.
//
// A movement's file has a header, and for each bone the turns it goes through: the frame each is for with what kind it is in
// the top bits, and x, y, z and w as numbers of 16 bits, or only w and one of the others when it turns about one axis.
// A bone's place is in three more lists, for x, y and z, and its size in the three after those. Each of theirs has the frame and a number, and may have two more
// that say how it curves on its way there from the one before.
#ifndef MOVEMENT_FILE_H
#define MOVEMENT_FILE_H
#include <math.h>
#include <stdint.h>
#include <string.h>

enum { MOVE_HEAD = 28, MOVE_LAST = 6, MOVE_BONES = 12, MOVE_TURNS = 44, MOVE_PLACES = 48, MOVE_SIZES = 60, MOVE_WAS_AT = 104, KEY_FRAME = 0x7ff, KEY_LAST = 0x800, KEY_LAST_PLACE = 0x2000, MOST_KEYS = 2048 };

static inline uint32_t big16(const uint8_t *p) { return (uint32_t)p[0] << 8 | p[1]; }
static inline uint32_t big32(const uint8_t *p) { return big16(p) << 16 | big16(p + 2); }
static inline float small_number(const uint8_t *p) {
  const uint32_t v = big16(p), power = v >> 10 & 31;
  return !power ? 0 : (v & 0x8000 ? -1.0f : 1.0f) * ldexpf(1 + (float)(v & 1023) / 1024, (int)power - 31);
}
static inline void turn_between(const float *a, const float *b, float t, float *out) {
  const float along = a[0] * b[0] + a[1] * b[1] + a[2] * b[2] + a[3] * b[3];
  float size = 0;
  for (int i = 0; i < 4; i++) out[i] = a[i] * (1 - t) + (along < 0 ? -b[i] : b[i]) * t, size += out[i] * out[i];
  size = size > 0 ? 1 / sqrtf(size) : 1;
  for (int i = 0; i < 4; i++) out[i] *= size;
}
// How a bone is turned at a frame, out of its list of turns. Returns 0 when it goes past the file's end.
static inline int turn_at(const uint8_t *p, const uint8_t *end, float frame, float *out) {
  float was[4] = {0, 0, 0, 1}, now[4] = {0, 0, 0, 1}, was_at = 0;
  for (int keys = 0; keys < MOST_KEYS; keys++) {
    if (end - p < 10) return 0;
    const uint32_t key = big16(p), kind = key >> 14;
    const float at = (float)(key & KEY_FRAME);
    if (kind == 1) {
      const int axis = (int)(key >> 12 & 3) - 1;
      now[0] = now[1] = now[2] = 0, now[3] = small_number(p + 4);
      if (axis >= 0) now[axis] = small_number(p + 2);
      p += 6;
    } else if (kind == 2) p += 2;
    else {
      for (int i = 0; i < 4; i++) now[i] = small_number(p + 2 + i * 2);
      p += 10;
    }
    if (at >= frame || key & KEY_LAST) {
      turn_between(keys ? was : now, now, at > was_at && frame < at ? (frame - was_at) / (at - was_at) : 1, out);
      return 1;
    }
    memcpy(was, now, sizeof was), was_at = at;
  }
  return 0;
}
// The same, in the size it has. For a turn it makes no difference, as it is brought to size one.
static inline float full_number(const uint8_t *p) { return small_number(p) * 32768; }
static inline int place_at(const uint8_t *p, const uint8_t *end, float frame, float *out);
// How long, wide and deep a bone is made at a frame: as it is where the movement says nothing.
static inline void sizes_at(const uint8_t *file, uint32_t bytes, int bone, float frame, float *out) {
  const uint32_t moved = big32(file + MOVE_WAS_AT) - MOVE_HEAD;
  for (uint32_t axis = 0; axis < 3; axis++) {
    out[axis] = 1;
    const uint32_t lists = big32(file + MOVE_HEAD + MOVE_SIZES + axis * 4) - moved;
    if (lists > bytes - (uint32_t)(bone + 1) * 4) continue;
    const uint32_t keys = big32(file + lists + (uint32_t)bone * 4);
    if (keys && keys - moved < bytes && !place_at(file + (keys - moved), file + bytes, frame, &out[axis])) out[axis] = 1;
  }
}
// Where a bone is along one axis at a frame, out of its list for it. Returns 0 when it goes past the file's end.
static inline int place_at(const uint8_t *p, const uint8_t *end, float frame, float *out) {
  float was = 0, now = 0, was_at = 0;
  for (int keys = 0; keys < MOST_KEYS; keys++) {
    if (end - p < 8) return 0;
    const uint32_t key = big16(p), kind = key >> 14;
    const float at = (float)(key & KEY_FRAME);
    float bend = 0, rise = 0;
    if (kind == 2) p += 2;
    else if (kind == 0) now = full_number(p + 2), p += 4;
    else now = full_number(p + 2), bend = full_number(p + 4), rise = full_number(p + 6), p += 8;
    if (at >= frame || key & KEY_LAST_PLACE) {
      if (!keys || at <= was_at || frame >= at) return *out = now, 1;
      const float t = (frame - was_at) / (at - was_at), way = now - was;
      *out = kind == 1 ? ((bend * t + rise) * t + way - bend - rise) * t + was : was + way * t;
      return 1;
    }
    was = now, was_at = at;
  }
  return 0;
}
#endif
