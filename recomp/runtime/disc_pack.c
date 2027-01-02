// Files of the game's disc, packed as the game has them (disc_pack.h).
#include <pthread.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "disc_pack.h"
#include "drive.h"
#include "guest_memory.h"
#include "options_words.h"

enum { MOST_BYTES = 8 << 20 };

const char *disc_folder(int language) {
  static const char *const folders[WORDS_LANGUAGES] = {"one_wii", "one_wii_lUS", "one_wii_lFRA", "one_wii_lGER", "one_wii_lITA", "one_wii_lSPA"};
  return folders[language >= 0 && language < WORDS_LANGUAGES ? language : WORDS_ENGLISH];
}

// ---- The disc's table of files, which the game keeps in memory.
static uint32_t find_file(uint32_t table, uint32_t from, uint32_t to, const char *path) {
  uint32_t names_at = table + rd32(table + 8) * 12;
  size_t part = strcspn(path, "/");
  for (uint32_t i = from; i < to; i = rd32(table + i * 12) >> 24 ? rd32(table + i * 12 + 8) : i + 1) {
    const char *name = (const char *)host(names_at + (rd32(table + i * 12) & 0xffffff));
    if (strncmp(name, path, part) || name[part]) continue;
    if (!path[part]) return i;
    return rd32(table + i * 12) >> 24 ? find_file(table, i + 1, rd32(table + i * 12 + 8), path + part + 1) : 0;
  }
  return 0;
}

// Nintendo's LZ11.
uint8_t *disc_unpack(const uint8_t *in, uint32_t size, uint32_t *bytes) {
  if (size < 8 || in[0] != 0x11) return 0;
  uint32_t at = 4, count = disc_little(in) >> 8, done = 0;
  if (!count) count = disc_little(in + 4), at = 8;
  if (!count || count > MOST_BYTES) return 0;
  uint8_t *out = malloc(count);
  while (out && done < count) {
    if (at >= size) break;
    int flags = in[at++];
    for (int bit = 0; bit < 8 && done < count; bit++, flags <<= 1) {
      if (at >= size) { free(out); return 0; }
      if (!(flags & 0x80)) { out[done++] = in[at++]; continue; }
      int kind = in[at] >> 4;
      if (at + (kind == 0 ? 3 : kind == 1 ? 4 : 2) > size) { free(out); return 0; }
      uint32_t length, back;
      if (kind == 0) length = ((in[at] & 15u) << 4 | in[at + 1] >> 4) + 17, back = ((in[at + 1] & 15u) << 8 | in[at + 2]) + 1, at += 3;
      else if (kind == 1) length = ((in[at] & 15u) << 12 | in[at + 1] << 4 | in[at + 2] >> 4) + 273, back = ((in[at + 2] & 15u) << 8 | in[at + 3]) + 1, at += 4;
      else length = (uint32_t)kind + 1, back = ((in[at] & 15u) << 8 | in[at + 1]) + 1, at += 2;
      if (back > done) { free(out); return 0; }
      while (length-- && done < count) out[done] = out[done - back], done++;
    }
  }
  if (out && done < count) { free(out); return 0; }
  *bytes = count;
  return out;
}

// One of the files in the folder: 8 bytes, then for each a name of 56, where it is and its size.
const uint8_t *disc_inside(const uint8_t *all, uint32_t bytes, const char *ending, uint32_t *size) {
  for (uint32_t at = 8; at + 64 <= bytes && all[at] >= ' ' && all[at] < 0x7f; at += 64) {
    const char *name = (const char *)all + at;
    size_t long_ = strnlen(name, 56), end = strlen(ending);
    uint32_t from = disc_little(all + at + 56), much = disc_little(all + at + 60);
    if (long_ < end || long_ == 56 || strcmp(name + long_ - end, ending) || from > bytes || much > bytes - from) continue;
    *size = much;
    return all + from;
  }
  return 0;
}

static uint32_t place_of(const char *path, uint64_t *offset) {
  const uint32_t table = rd32(0x80000038), entry = host(table) && !(table & 3) ? find_file(table, 1, rd32(table + 8), path) : 0;
  *offset = entry ? (uint64_t)rd32(table + entry * 12 + 4) << 2 : 0;
  return entry ? rd32(table + entry * 12 + 8) : 0;
}

static uint8_t *read_unpacked(uint64_t offset, uint32_t size, uint32_t *bytes) {
  uint8_t *packed = size && size < MOST_BYTES ? malloc(size) : 0, *all = 0;
  *bytes = 0;
  if (packed && drive_read(offset, size, packed)) all = disc_unpack(packed, size, bytes);
  free(packed);
  return all;
}

// ---- Folders got ready ahead on a thread of their own, and kept: from a hard disk, one can take a third of a second.
enum { READY = 4 };
static struct Ready { char path[96]; uint64_t offset; uint32_t size, bytes; uint8_t *all; pthread_t reader; int reading; } ready[READY];
static int ready_count;

static void *get_ready(void *of) {
  struct Ready *one = of;
  one->all = read_unpacked(one->offset, one->size, &one->bytes);
  return 0;
}

static struct Ready *ready_one(const char *path) {
  for (int i = 0; i < ready_count; i++) if (!strcmp(ready[i].path, path)) return &ready[i];
  return 0;
}

void disc_prepare(const char *path) {
  if (ready_count == READY || strlen(path) >= sizeof ready[0].path || ready_one(path)) return;
  struct Ready *one = &ready[ready_count];
  if (!(one->size = place_of(path, &one->offset))) return;
  strcpy(one->path, path);
  if (!pthread_create(&one->reader, 0, get_ready, one)) one->reading = 1, ready_count++;
}

uint8_t *disc_unpacked(const char *path, uint32_t *bytes) {
  struct Ready *one = ready_one(path);
  if (one && one->reading) pthread_join(one->reader, 0), one->reading = 0;
  uint8_t *own = one && one->all ? malloc(one->bytes) : 0;
  if (own) return *bytes = one->bytes, memcpy(own, one->all, one->bytes);
  uint64_t offset;
  const uint32_t size = place_of(path, &offset);
  return read_unpacked(offset, size, bytes);
}
