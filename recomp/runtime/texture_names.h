// What a texture is called in a pack: Dolphin's names, so its tools and packs fit. From the
// picture's own bytes, and the part of its palette it uses.
#pragma once
#include <stdint.h>
#include <stdio.h>
#include <string.h>

static inline uint64_t xxh_turn(uint64_t v, int by) { return v << by | v >> (64 - by); }
static inline uint64_t xxh_read(const uint8_t *p) { uint64_t v; memcpy(&v, p, 8); return v; }
// XXH64 with seed 0, from its published description.
static inline uint64_t xxh64(const uint8_t *p, size_t length) {
  const uint64_t A = 11400714785074694791ull, B = 14029467366897019727ull, C = 1609587929392839161ull, D = 9650029242287828579ull, E = 2870177450012600261ull;
  const uint8_t *end = p + length;
  uint64_t h;
  if (length >= 32) {
    uint64_t lane[4] = {A + B, B, 0, 0 - A};
    for (; end - p >= 32; p += 32) for (int i = 0; i < 4; i++) lane[i] = xxh_turn(lane[i] + xxh_read(p + i * 8) * B, 31) * A;
    h = xxh_turn(lane[0], 1) + xxh_turn(lane[1], 7) + xxh_turn(lane[2], 12) + xxh_turn(lane[3], 18);
    for (int i = 0; i < 4; i++) h = (h ^ xxh_turn(lane[i] * B, 31) * A) * A + D;
  } else h = E;
  h += length;
  for (; end - p >= 8; p += 8) h = xxh_turn(h ^ xxh_turn(xxh_read(p) * B, 31) * A, 27) * A + D;
  if (end - p >= 4) { uint32_t v; memcpy(&v, p, 4); h = xxh_turn(h ^ v * A, 23) * B + C; p += 4; }
  for (; p < end; p++) h = xxh_turn(h ^ *p * E, 11) * A;
  h = (h ^ h >> 33) * B;
  h = (h ^ h >> 29) * C;
  return h ^ h >> 32;
}

typedef struct { uint64_t picture, palette; uint16_t width, height; uint8_t format; } TextureName;

// `palette` is where the picture's colors start, big-endian words, or 0 when it has its own.
static inline TextureName texture_name(const uint8_t *data, uint32_t bytes, const uint8_t *palette, int format, uint32_t width, uint32_t height) {
  TextureName name = {xxh64(data, bytes), 0, (uint16_t)width, (uint16_t)height, (uint8_t)format};
  if (palette && (format == 8 || format == 9)) {
    uint32_t low = 255, high = 0;
    for (uint32_t i = 0; i < bytes; i++) {
      uint32_t a = format == 8 ? data[i] >> 4 : data[i], b = format == 8 ? data[i] & 15 : data[i];
      if (a < low) low = a;
      if (b < low) low = b;
      if (a > high) high = a;
      if (b > high) high = b;
    }
    name.palette = xxh64(palette + low * 2, (high + 1 - low) * 2);
  }
  return name;
}
// Where a path's own name for the texture begins, or its end.
static inline const char *texture_name_start(const char *path) {
  for (const char *p = path; *p; p++) if (*p == '/' || *p == '\\') path = p + 1;
  const char *found = strstr(path, "tex1_");
  return found ? found : path + strlen(path);
}

// From a file's name, in any folder and with anything before it, such as what it is ("ch_sonic_a__tex1_...").
// Returns whether it is a texture's: "tex1_<width>x<height>[_m]_<picture>[_<palette>]_<format>.png".
// As in Dolphin, a palette of "$" is any. Its separate smaller levels ("_mip1") aren't used: they are made from the picture.
static inline int texture_name_read(const char *path, TextureName *name, int *any_palette) {
  path = texture_name_start(path);
  unsigned width, height, format;
  unsigned long long picture, palette = 0;
  char dot[8] = {0};
  int used = 0, end = 0;
  *any_palette = 0;
  if (sscanf(path, "tex1_%4ux%4u%n", &width, &height, &used) != 2) return 0;
  path += used;
  if (!strncmp(path, "_m_", 3)) path += 2;
  if (sscanf(path, "_%16llx%n", &picture, &used) != 1) return 0;
  path += used;
  if (!strncmp(path, "_$_", 3)) *any_palette = 1, path += 2;
  else if (sscanf(path, "_%16llx_%n", &palette, &used) == 1 && used >= 18) path += used - 1;
  else palette = 0;
  if (sscanf(path, "_%2u.%3[pPnNgG]%n", &format, dot, &end) != 2 || path[end] || (dot[0] | 32) != 'p' || (dot[1] | 32) != 'n' || (dot[2] | 32) != 'g' || format > 14 || width > 1024 || height > 1024) return 0;
  *name = (TextureName){picture, palette, (uint16_t)width, (uint16_t)height, (uint8_t)format};
  return 1;
}

static inline void texture_name_say(const TextureName *n, int levels, char *out, size_t room) {
  int at = snprintf(out, room, "tex1_%dx%d%s_%016llx", n->width, n->height, levels ? "_m" : "", (unsigned long long)n->picture);
  if (n->format == 8 || n->format == 9) at += snprintf(out + at, room - (size_t)at, "_%016llx", (unsigned long long)n->palette);
  snprintf(out + at, room - (size_t)at, "_%d", n->format);
}
