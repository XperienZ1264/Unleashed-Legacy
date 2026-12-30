// The player's own icons for a game's data (save_icons.h).
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "pad_icons.h"
#include "save_icons.h"

// The file recomp/tools/save_icons.py writes: "SUIC", how many, width, height (little-endian
// words), the order of the file select's list (16 bytes), then each icon's RGBA pixels.
enum { HEADER = 32, MOST = 16, GAME_SIDE = 128, GAME_BYTES = GAME_SIDE * GAME_SIDE * 2, FORMAT_RGB5A3 = 5 };

static pthread_once_t once = PTHREAD_ONCE_INIT;
static int count, side;
static uint8_t order[MOST];
static uint8_t *pictures;              // count * side * side * 4
static uint8_t painted[MOST][GAME_BYTES];  // Each as the game's memory gets it.
static uint64_t painted_hash[MOST];

static uint64_t fnv(const uint8_t *data, uint32_t bytes) {
  uint64_t hash = 1469598103934665603ull;
  for (uint32_t i = 0; i < bytes; i++) hash = (hash ^ data[i]) * 1099511628211ull;
  return hash;
}

// An icon made half as large, premultiplied, in the game's RGB5A3 tiles of 4 by 4 pixels,
// big-endian: opaque pixels as 1rrrrrgggggbbbbb, the others as 0aaarrrrggggbbbb.
static void make_game_picture(int number) {
  const uint8_t *from = pictures + (size_t)number * side * side * 4;
  int step = side / GAME_SIDE;
  uint8_t *out = painted[number];
  for (int y = 0; y < GAME_SIDE; y++) {
    for (int x = 0; x < GAME_SIDE; x++) {
      float sum[4] = {0, 0, 0, 0};
      for (int j = 0; j < step; j++) {
        for (int i = 0; i < step; i++) {
          const uint8_t *p = from + ((size_t)(y * step + j) * side + x * step + i) * 4;
          float a = p[3] / 255.0f;
          sum[0] += p[0] * a, sum[1] += p[1] * a, sum[2] += p[2] * a, sum[3] += a;
        }
      }
      float a = sum[3] / (step * step);
      float r = sum[3] > 0 ? sum[0] / sum[3] : 0, g = sum[3] > 0 ? sum[1] / sum[3] : 0, b = sum[3] > 0 ? sum[2] / sum[3] : 0;
      uint16_t v;
      if (a >= 0.97f) {
        v = (uint16_t)(0x8000 | ((int)(r * 31 / 255 + 0.5f) << 10) | ((int)(g * 31 / 255 + 0.5f) << 5) | (int)(b * 31 / 255 + 0.5f));
      } else {
        v = (uint16_t)(((int)(a * 7 + 0.5f) << 12) | ((int)(r * 15 / 255 + 0.5f) << 8) | ((int)(g * 15 / 255 + 0.5f) << 4) | (int)(b * 15 / 255 + 0.5f));
      }
      int tile = (y / 4) * (GAME_SIDE / 4) + x / 4, within = (y % 4) * 4 + x % 4;
      out[(tile * 16 + within) * 2] = (uint8_t)(v >> 8);
      out[(tile * 16 + within) * 2 + 1] = (uint8_t)v;
    }
  }
  painted_hash[number] = fnv(out, GAME_BYTES);
}

static void load(void) {
  char path[1024];
  pad_icons_file("iconos-partidas.bin", "ICONOS_PARTIDAS", path, sizeof path);
  FILE *file = fopen(path, "rb");
  uint8_t header[HEADER];
  if (!file) return;
  int n = 0, w = 0, h = 0;
  if (fread(header, 1, HEADER, file) == HEADER && !memcmp(header, "SUIC", 4)) {
    memcpy(&n, header + 4, 4), memcpy(&w, header + 8, 4), memcpy(&h, header + 12, 4);
  }
  size_t bytes = (size_t)n * w * h * 4;
  if (n < 1 || n > MOST || w != h || w < GAME_SIDE || w % GAME_SIDE || w > 2048) {
    fprintf(stderr, "save icons: %s is not a file of icons\n", path);
  } else if (!(pictures = malloc(bytes)) || fread(pictures, 1, bytes, file) != bytes) {
    fprintf(stderr, "save icons: %s is cut short\n", path);
    free(pictures), pictures = 0;
  } else {
    side = w;
    memcpy(order, header + 16, MOST);
    for (int i = 0; i < n; i++) if (order[i] >= n) order[i] = (uint8_t)i;
    for (int i = 0; i < n; i++) make_game_picture(i);
    count = n;
    fprintf(stderr, "save icons: %d icons of %dx%d from %s\n", n, w, h, path);
  }
  fclose(file);
}

int save_icons_count(void) {
  pthread_once(&once, load);
  return count;
}

int save_icons_at(int place) {
  return save_icons_count() && place >= 0 && place < count ? order[place] : 0;
}

void save_icons_paint(uint32_t address, int number) {
  if (!save_icons_count()) return;
  if (number < 0 || number >= count) number = 0;
  memcpy(host(address), painted[number], GAME_BYTES);
}

const uint8_t *save_icons_picture(int number, int *wide) {
  if (number < 0 || number >= save_icons_count()) return 0;
  *wide = side;
  return pictures + (size_t)number * side * side * 4;
}

uint64_t save_icons_key(uint32_t address) {
  (void)address;
  return 0;  // An icon's picture is known by its bytes alone and never changes.
}

int save_icons_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height) {
  (void)address;
  if (format != FORMAT_RGB5A3 || *width != GAME_SIDE || *height != GAME_SIDE || bytes != GAME_BYTES || !save_icons_count()) return 0;
  uint64_t hash = fnv(source, bytes);
  for (int i = 0; i < count; i++) {
    if (hash == painted_hash[i] && !memcmp(source, painted[i], GAME_BYTES)) {
      *rgba = pictures + (size_t)i * side * side * 4, *width = *height = (uint32_t)side;
      return 1;
    }
  }
  return 0;
}

// The texts, as one_wii*/font/save_main.one has them in each language: a text is a count and
// a number for each letter (spaces written as two narrow ones), and keeps its count, so a new
// one is centred with spaces. "Selecciona un Mii o un icono." (Sub01_02) and "¿Usar este
// Mii/icono?" (Sub02_00), in English, French, German, Italian, Spanish, and the first in
// Japanese (the second doesn't name a Mii there).
static const struct { const char *name; int count; uint8_t was[48], is[48]; } texts[] = {
  {"Sub01_02", 33, {23, 24, 13, 11, 27, 13, 14, 14, 38, 31, 37, 37, 27, 13, 14, 14, 11, 14, 14, 39, 28, 28, 14, 14, 37, 35, 14, 14, 40, 38, 37, 29, 41}, {14, 14, 14, 14, 23, 24, 13, 11, 27, 13, 14, 14, 38, 31, 37, 37, 27, 13, 14, 14, 11, 29, 14, 14, 40, 38, 37, 29, 41, 14, 14, 14, 14}},
  {"Sub02_00", 20, {43, 27, 13, 14, 14, 16, 31, 28, 27, 14, 14, 39, 28, 28, 44, 28, 38, 37, 29, 33}, {14, 14, 43, 27, 13, 14, 14, 16, 31, 28, 27, 14, 14, 28, 38, 37, 29, 33, 14, 14}},
  {"Sub01_02", 45, {37, 14, 19, 28, 29, 29, 14, 38, 16, 16, 31, 36, 11, 28, 15, 28, 30, 16, 16, 19, 12, 16, 16, 39, 28, 28, 16, 16, 11, 19, 16, 16, 19, 12, 14, 16, 16, 28, 31, 40, 12, 14, 41, 16, 16}, {16, 16, 16, 16, 16, 16, 37, 14, 19, 28, 29, 29, 14, 38, 16, 16, 31, 36, 11, 28, 15, 28, 30, 16, 16, 19, 12, 14, 16, 16, 28, 31, 40, 12, 14, 41, 16, 16, 16, 16, 16, 16, 16, 16, 16}},
  {"Sub02_00", 38, {26, 27, 28, 29, 28, 15, 14, 30, 16, 16, 31, 14, 27, 27, 14, 16, 16, 28, 31, 40, 12, 14, 16, 16, 11, 19, 16, 16, 31, 14, 16, 16, 39, 28, 28, 16, 16, 32}, {16, 16, 16, 16, 16, 16, 26, 27, 28, 29, 28, 15, 14, 30, 16, 16, 31, 14, 27, 27, 14, 16, 16, 28, 31, 40, 12, 14, 16, 16, 32, 16, 16, 16, 16, 16, 16, 16}},
  {"Sub01_02", 42, {33, 12, 17, 17, 13, 19, 19, 31, 34, 35, 14, 13, 19, 19, 13, 12, 18, 19, 19, 36, 12, 12, 19, 19, 37, 15, 13, 30, 19, 19, 13, 12, 18, 19, 19, 10, 38, 28, 39, 37, 14, 40}, {19, 19, 19, 19, 19, 19, 19, 19, 33, 12, 17, 17, 13, 19, 19, 31, 34, 35, 14, 13, 19, 19, 13, 12, 18, 19, 19, 10, 38, 28, 39, 37, 14, 40, 19, 19, 19, 19, 19, 19, 19, 19}},
  {"Sub02_00", 37, {26, 12, 13, 27, 13, 27, 19, 19, 36, 12, 12, 19, 19, 37, 15, 13, 30, 19, 19, 10, 38, 28, 39, 37, 14, 19, 19, 29, 13, 30, 31, 13, 18, 15, 13, 18, 32}, {19, 19, 19, 19, 19, 26, 12, 13, 27, 13, 27, 19, 19, 10, 38, 28, 39, 37, 14, 19, 19, 29, 13, 30, 31, 13, 18, 15, 13, 18, 32, 19, 19, 19, 19, 19, 19}},
  {"Sub01_02", 36, {36, 29, 26, 29, 27, 13, 17, 35, 11, 28, 29, 14, 14, 31, 35, 14, 14, 37, 13, 13, 14, 14, 17, 14, 14, 31, 35, 11, 14, 14, 13, 18, 17, 35, 11, 38}, {14, 14, 14, 14, 14, 14, 36, 29, 26, 29, 27, 13, 17, 35, 11, 28, 29, 14, 14, 31, 35, 11, 14, 14, 13, 18, 17, 35, 11, 38, 14, 14, 14, 14, 14, 14}},
  {"Sub02_00", 38, {25, 12, 13, 26, 13, 27, 27, 11, 28, 29, 14, 14, 30, 31, 29, 32, 12, 11, 14, 14, 13, 18, 17, 35, 11, 14, 14, 17, 14, 14, 31, 35, 14, 14, 37, 13, 13, 33}, {14, 14, 14, 14, 14, 14, 25, 12, 13, 26, 13, 27, 27, 11, 28, 29, 14, 14, 30, 31, 29, 32, 12, 11, 14, 14, 13, 18, 17, 35, 11, 33, 14, 14, 14, 14, 14, 14}},
  {"Sub01_02", 34, {37, 17, 38, 17, 30, 30, 35, 13, 31, 11, 15, 15, 19, 31, 15, 15, 39, 35, 35, 15, 15, 13, 15, 15, 19, 31, 15, 15, 35, 30, 13, 31, 13, 40}, {15, 15, 15, 15, 15, 15, 37, 17, 38, 17, 30, 30, 35, 13, 31, 11, 15, 15, 19, 31, 15, 15, 35, 30, 13, 31, 13, 40, 15, 15, 15, 15, 15, 15}},
  {"Sub02_00", 23, {27, 44, 14, 11, 29, 15, 15, 17, 14, 12, 17, 15, 15, 39, 35, 35, 45, 35, 30, 13, 31, 13, 32}, {15, 15, 27, 44, 14, 11, 29, 15, 15, 17, 14, 12, 17, 15, 15, 35, 30, 13, 31, 13, 32, 15, 15}},
  {"Sub01_02", 17, {12, 45, 45, 14, 35, 46, 39, 47, 48, 42, 49, 50, 30, 51, 52, 53, 54}, {14, 14, 46, 39, 47, 48, 42, 49, 50, 30, 51, 52, 53, 54, 14, 14, 14}},
};
enum { TEXTS = sizeof texts / sizeof texts[0] };

static uint32_t big(const uint8_t *p) { return (uint32_t)p[0] << 24 | p[1] << 16 | p[2] << 8 | p[3]; }
static uint32_t little(const uint8_t *p) { return (uint32_t)p[3] << 24 | p[2] << 16 | p[1] << 8 | p[0]; }

// The archive: "one.", how many files, then for each 0x38 bytes of name and its place and
// size (little-endian). In the texts' file each text has its name's length, the name filled
// out to whole words, the count and the numbers (big-endian words).
void save_icons_texts(uint32_t archive) {
  if (!save_icons_count() || !archive) return;
  const uint8_t *one = host(archive);
  if (memcmp(one, "one.", 4)) return;
  uint32_t files = little(one + 4);
  for (uint32_t f = 0; f < files && f < 64; f++) {
    const uint8_t *entry = one + 8 + f * 0x40;
    size_t length = strnlen((const char *)entry, 0x38);
    if (length < 4 || memcmp(entry + length - 4, ".fco", 4)) continue;
    uint8_t *fco = host(archive + little(entry + 0x38));
    uint32_t size = little(entry + 0x3c);
    for (int t = 0; t < TEXTS; t++) {
      size_t name = strlen(texts[t].name), padded = (name + 3) / 4 * 4;
      for (uint32_t at = 0; at + 8 + padded + 4 * (uint32_t)texts[t].count <= size; at += 4) {
        if (big(fco + at) != name || memcmp(fco + at + 4, texts[t].name, name) || big(fco + at + 4 + padded) != (uint32_t)texts[t].count) continue;
        uint8_t *letters = fco + at + 8 + padded;
        int same = 1;
        for (int i = 0; i < texts[t].count && same; i++) same = big(letters + i * 4) == texts[t].was[i];
        if (!same) continue;
        for (int i = 0; i < texts[t].count; i++) {
          letters[i * 4] = letters[i * 4 + 1] = letters[i * 4 + 2] = 0;
          letters[i * 4 + 3] = texts[t].is[i];
        }
        fprintf(stderr, "save icons: text %s of %d letters speaks of icons only\n", texts[t].name, texts[t].count);
      }
    }
  }
}
