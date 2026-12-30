// The words at the bottom of the world map (footer_words.h).
//
// They are painted in pictures the game loads once, with the map, so after a change of language they stayed
// in the old one until the map was left. Where each picture is in memory is known from the drawing, and the one
// of the language chosen is read from the disc and put in its place: they are all as large, colors included.
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "disc_pack.h"
#include "footer_words.h"
#include "guest_memory.h"
#include "options_menu.h"
#include "options_words.h"

enum { PLACES = 8, GVR_HEADER = 16, COLORS = 32 };  // A picture's file: its header, its 16 colors and its pixels. In memory the header is gone.

static const struct { const char *folder, *name; uint32_t bytes; uint64_t hash[WORDS_LANGUAGES]; } pictures[] = {
  {"KeyMain", "ui_key_00.gvr", 16384, {0xa72a2ce08179f767ull, 0xffc95b778114f9eaull, 0x4ecd68cb7192f2abull, 0x4271f0fb722b7994ull, 0x1a93f40541157d86ull, 0x1d291048388917c9ull}},
  {"KeyMain", "ui_key_01.gvr", 4096, {0x859c16aac4f50458ull, 0x05c91142cc347455ull, 0x0d42126af333b9f9ull, 0xaffd1bdf33ad8061ull, 0x78e4ce8773c17583ull, 0x66031adec418e2ecull}},
  {"KeyMain", "ui_key_04.gvr", 4096, {0x36d59cd162f24adaull, 0xd06deb952609a68cull, 0xd4113ee7716a7548ull, 0x41ae55d70fba2824ull, 0x6ea55bdd4ac461c9ull, 0xa1f9375ff52e9f82ull}},
  {"ui_medal_list", "ui_ml_navi.gvr", 8192, {0x1781a618f30d6125ull, 0x3ae4aa9bf9b38fb9ull, 0x38b9d629be5e3cabull, 0x3cd473fae274450full, 0x3046f59cf3d7a7aeull, 0x645a3a2730050d2aull}},
};
enum { PICTURES = sizeof pictures / sizeof *pictures };

static struct { uint32_t address; int picture; } places[PLACES];
static int next_place;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static uint64_t hash_of(const uint8_t *p, size_t bytes) {
  uint64_t hash = 1469598103934665603ull;
  for (size_t i = 0; i < bytes; i++) hash = (hash ^ p[i]) * 0x100000001b3ull;
  return hash;
}
static int language_of(int picture, uint64_t hash) {
  for (int i = 0; i < WORDS_LANGUAGES; i++) if (pictures[picture].hash[i] == hash) return i;
  return -1;
}

void footer_words_see(uint32_t address, const uint8_t *source, uint32_t bytes) {
  uint64_t hash = 0;
  for (int i = 0; i < PICTURES; i++) {
    if (pictures[i].bytes != bytes) continue;
    if (!hash) hash = hash_of(source, bytes);
    if (language_of(i, hash) < 0) continue;
    pthread_mutex_lock(&lock);
    int at = 0;
    while (at < PLACES && places[at].address != address) at++;
    if (at == PLACES) at = next_place, next_place = (next_place + 1) % PLACES;
    places[at].address = address, places[at].picture = i;
    pthread_mutex_unlock(&lock);
    return;
  }
}

static void put(uint32_t address, int picture, int language) {
  uint8_t *pixels = host(address | 0x80000000u);
  const uint32_t bytes = pictures[picture].bytes;
  // Only over a whole one: the memory may be something else's by now.
  if (!pixels) return;
  for (const uint8_t *color = pixels - COLORS; color < pixels; color += 2) if ((color[0] & 15) != 15 || color[1] != 0xff) return;  // White, more or less clear.
  const int is = language_of(picture, hash_of(pixels, bytes));
  if (is < 0 || is == language) return;
  char path[64];
  uint32_t all_bytes = 0, size = 0;
  snprintf(path, sizeof path, "%s/work/%s.onz", disc_folder(language), pictures[picture].folder);
  uint8_t *all = disc_unpacked(path, &all_bytes);
  const uint8_t *file = all ? disc_inside(all, all_bytes, pictures[picture].name, &size) : 0;
  int worked = 0;
  for (uint32_t at = 0; file && !worked && at + GVR_HEADER + COLORS + bytes <= size && at < 64; at += 4) {
    if (memcmp(file + at, "GVRT", 4)) continue;
    const uint8_t *from = file + at + GVR_HEADER;
    if (hash_of(from + COLORS, bytes) != pictures[picture].hash[language]) break;
    memcpy(pixels - COLORS, from, COLORS + bytes);
    worked = 1;
  }
  free(all);
  fprintf(stderr, "map: %s %s\n", pictures[picture].name, worked ? "is in the language chosen" : "can't be read in the language chosen");
}

void footer_words_step(void) {
  static int language = -1;
  const int now = options_menu_language();
  int turned = language != now;
  for (int i = 0; i < PLACES; i++) {
    pthread_mutex_lock(&lock);
    const uint32_t address = places[i].address;
    const int picture = places[i].picture;
    pthread_mutex_unlock(&lock);
    static uint32_t done[PLACES];
    if (!address || (!turned && done[i] == address)) continue;
    done[i] = address;
    put(address, picture, now);
  }
  language = now;
}
