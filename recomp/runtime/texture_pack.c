// Texture packs (texture_pack.h).
//
// Several packs can be in use, the first before the rest: they are read into one list, where a
// texture that more than one has is found in the first of them. A few threads of its own read them: one finds what they hold, and then each picture is
// read the first time the game shows its texture, which stays the game's own until the picture is
// ready. The graphics side takes the finished ones a few at a time, so a stage that brings many
// doesn't stop the game, and keeps the newest in memory up to a limit: one let go is read again
// if it's needed. Changing the pack hands the old one back to the threads, which free it.
#include "texture_pack.h"

#include <ctype.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <zlib.h>

#include "gx.h"
#include "texture_files.h"
#include "texture_names.h"

enum { WORKERS = 3, MOST_SIDE = 4096, MOST_FILE = 128 << 20, PATH_ROOM = 1024, QUEUE = 8192, IDLE_FRAMES = 3 };
static const uint64_t MOST_HELD = 1024ull << 20, MOST_UNTAKEN = 192ull << 20, TAKEN_A_FRAME = 24ull << 20;
static const uint64_t MOST_PICTURE = 56ull << 20;  // What the card is sent at once, at most (gx_vulkan_device.c).

typedef enum { WAITING, ASKED, READY, LET_GO, FAILED } State;
typedef struct Pack Pack;
typedef struct Entry {
  TextureName name;
  int any_palette;
  char *path;                      // A file's, or its name in a .zip.
  uint64_t at;                     // In a .zip: where it is, how much there is of it, and how it's packed.
  uint32_t packed, whole;
  int method;
  Pack *pack;
  const char *zip;                 // The .zip it is in, or 0.
  int order;                       // Which pack it is from: 0 is the first.
  struct Entry *next;              // Among the finished.
  State state;                     // The graphics side's, as the rest is but while ASKED.
  uint8_t *rgba;
  uint32_t width, height;
  int levels, shown;
  unsigned loads, used_frame;
} Entry;
struct Pack {
  char *zips[TEXTURE_PACKS_USED];
  Entry *entries;
  uint32_t count, room;
  uint64_t shapes[16];             // Which sizes and formats there are, to leave out at once what can't be here.
  int reading;                     // How many threads are at its pictures.
  Pack *next;                      // Among the ones to free.
};

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t wake = PTHREAD_COND_INITIALIZER;
static char wanted[TEXTURE_PACKS_ROOM];
typedef struct { char name[TEXTURE_PACK_NAME]; TexturePackStatus status; int pictures; } Source;
static Source sources[TEXTURE_PACKS_USED];  // The ones wanted, and what each turned out to be.
static int sources_count;
static unsigned wanted_serial, built_serial;
static int building, started;
static Pack *current, *coming, *leaving;
static int coming_ready;
static Entry *queue[QUEUE], *finished, **finished_end = &finished;
static unsigned queue_from, queue_to;
static uint64_t untaken;
static atomic_int showing = 1, status_now, status_count, anything;
static atomic_uint serial;

// The graphics side's alone.
typedef struct { uint64_t identity; Entry *entry; } Known;
static Known *known;
static uint32_t known_room, known_count;
static unsigned pack_number, last_frame;
static uint64_t held;
static int shows, behind;  // What was last asked, and whether some pictures still have to come back on.

static uint32_t big(const uint8_t *p) { return (uint32_t)p[0] << 24 | (uint32_t)p[1] << 16 | (uint32_t)p[2] << 8 | p[3]; }
static uint32_t word(const uint8_t *p) { return (uint32_t)p[3] << 24 | (uint32_t)p[2] << 16 | (uint32_t)p[1] << 8 | p[0]; }
static uint32_t half(const uint8_t *p) { return (uint32_t)p[1] << 8 | p[0]; }
static uint64_t wide(const uint8_t *p) { return (uint64_t)word(p + 4) << 32 | word(p); }

// ---- PNG: every kind but the interlaced ones. Room is left after the picture for its smaller levels.
static uint8_t *read_png(const uint8_t *bytes, size_t size, uint32_t *out_width, uint32_t *out_height) {
  static const uint8_t many[7] = {1, 0, 3, 1, 2, 0, 4};
  uint8_t *packed = 0, *raw = 0, *rgba = 0, colors[256][4];
  memset(colors, 255, sizeof colors);
  size_t packed_size = 0;
  uint32_t width = 0, height = 0, channels = 0, depth = 0;
  int type = -1;
  if (size < 45 || memcmp(bytes, "\x89PNG\r\n\x1a\n", 8) || !(packed = malloc(size))) goto done;
  for (size_t at = 8; at + 12 <= size;) {
    size_t length = big(bytes + at);
    const uint8_t *data = bytes + at + 8;
    if (length > size - at - 12) goto done;
    if (!memcmp(data - 4, "IHDR", 4) && length >= 13) {
      width = big(data), height = big(data + 4), depth = data[8], type = data[9];
      channels = type < 7 ? many[type] : 0;
      int deep = depth == 8 || (depth == 16 && type != 3) || ((depth == 1 || depth == 2 || depth == 4) && (type == 0 || type == 3));
      if (!deep || data[12] || !channels || !width || !height || width > MOST_SIDE || height > MOST_SIDE) goto done;
    } else if (!memcmp(data - 4, "PLTE", 4)) {
      for (size_t i = 0; i < length / 3 && i < 256; i++) memcpy(colors[i], data + i * 3, 3);
    } else if (!memcmp(data - 4, "tRNS", 4) && type == 3) {
      for (size_t i = 0; i < length && i < 256; i++) colors[i][3] = data[i];
    } else if (!memcmp(data - 4, "IDAT", 4)) memcpy(packed + packed_size, data, length), packed_size += length;
    at += length + 12;
  }
  if (!channels) goto done;
  const size_t row = ((size_t)width * channels * depth + 7) / 8, pixel = channels * depth >= 8 ? channels * depth / 8 : 1;
  uLongf raw_size = (uLongf)((row + 1) * height);
  if (!(raw = malloc(raw_size)) || uncompress(raw, &raw_size, packed, (uLong)packed_size) != Z_OK || raw_size != (row + 1) * height) goto done;
  if (!(rgba = malloc((size_t)width * height * 4 * 4 / 3 + 4096))) goto done;
  for (uint32_t y = 0; y < height; y++) {
    uint8_t *line = raw + (row + 1) * y + 1, *above = y ? line - row - 1 : 0, filter = line[-1];
    for (size_t x = 0; filter && x < row; x++) {
      int a = x >= pixel ? line[x - pixel] : 0, b = above ? above[x] : 0, c = above && x >= pixel ? above[x - pixel] : 0, add = 0;
      if (filter == 1) add = a;
      else if (filter == 2) add = b;
      else if (filter == 3) add = (a + b) / 2;
      else if (filter == 4) { int p = a + b - c, pa = abs(p - a), pb = abs(p - b), pc = abs(p - c); add = pa <= pb && pa <= pc ? a : pb <= pc ? b : c; }
      line[x] = (uint8_t)(line[x] + add);
    }
    uint8_t *to = rgba + (size_t)y * width * 4;
    const size_t step = depth == 16 ? 2 : 1;  // Of 16 bits, the upper 8.
    for (uint32_t x = 0; x < width; x++, to += 4) {
      uint8_t few = 0;
      const uint8_t *from = line + x * channels * step;
      if (depth < 8) few = line[x * depth / 8] >> (8 - depth - x * depth % 8) & ((1u << depth) - 1), from = &few;
      if (type == 3) memcpy(to, colors[*from], 4);
      else if (channels >= 3) to[0] = from[0], to[1] = from[step], to[2] = from[2 * step], to[3] = channels == 4 ? from[3 * step] : 255;
      else to[0] = to[1] = to[2] = depth < 8 ? (uint8_t)(few * 255 / ((1u << depth) - 1)) : from[0], to[3] = channels == 2 ? from[step] : 255;
    }
  }
  *out_width = width, *out_height = height;
done:
  free(packed), free(raw);
  return rgba;
}

// Each level is half the last, its colors weighed by their alpha so what is see-through doesn't show at the edges.
static int make_levels(uint8_t *rgba, uint32_t width, uint32_t height) {
  int levels = 1;
  for (uint8_t *from = rgba; width > 1 || height > 1; levels++) {
    uint32_t w = width > 1 ? width / 2 : 1, h = height > 1 ? height / 2 : 1;
    uint8_t *to = from + (size_t)width * height * 4, *out = to;
    for (uint32_t y = 0; y < h; y++) for (uint32_t x = 0; x < w; x++, out += 4) {
      uint32_t sum[4] = {0}, plain[3] = {0};
      for (int i = 0; i < 4; i++) {
        uint32_t sx = x * 2 + (uint32_t)(i & 1), sy = y * 2 + (uint32_t)(i >> 1);
        const uint8_t *p = from + ((size_t)(sy < height ? sy : height - 1) * width + (sx < width ? sx : width - 1)) * 4;
        for (int k = 0; k < 3; k++) sum[k] += p[k] * (uint32_t)p[3], plain[k] += p[k];
        sum[3] += p[3];
      }
      for (int k = 0; k < 3; k++) out[k] = (uint8_t)(sum[3] ? (sum[k] + sum[3] / 2) / sum[3] : plain[k] / 4);
      out[3] = (uint8_t)((sum[3] + 2) / 4);
    }
    from = to, width = w, height = h;
  }
  return levels;
}
// What a picture takes with its smaller levels.
static uint64_t size_held(const Entry *e) { return (uint64_t)e->width * e->height * 16 / 3; }

// ---- What a pack holds.
static uint32_t shape_of(const TextureName *n) { return (n->width * 31u + n->height * 1009u + n->format * 7919u) % 1024; }

static Entry *add(Pack *pack, const char *path, int order) {
  TextureName name;
  int any;
  if (!texture_name_read(path, &name, &any)) return 0;
  if (pack->count == pack->room) {
    Entry *more = realloc(pack->entries, (pack->room ? pack->room * 2 : 256) * sizeof *more);
    if (!more) return 0;
    pack->entries = more, pack->room = pack->room ? pack->room * 2 : 256;
  }
  Entry *entry = &pack->entries[pack->count];
  *entry = (Entry){.name = name, .any_palette = any, .path = strdup(path), .pack = pack, .order = order};
  if (!entry->path) return 0;
  pack->count++;
  uint32_t shape = shape_of(&name);
  pack->shapes[shape / 64] |= 1ull << shape % 64;
  return entry;
}

static int by_picture(const void *a, const void *b) {
  const Entry *x = a, *y = b;
  if (x->name.picture != y->name.picture) return x->name.picture < y->name.picture ? -1 : 1;
  if (x->order != y->order) return x->order - y->order;
  if (x->any_palette != y->any_palette) return x->any_palette - y->any_palette;  // The palette's own first.
  return strcmp(x->path, y->path);
}

static void free_pack(Pack *pack) {
  for (uint32_t i = 0; i < pack->count; i++) free(pack->entries[i].path), free(pack->entries[i].rgba);
  for (int i = 0; i < TEXTURE_PACKS_USED; i++) free(pack->zips[i]);
  free(pack->entries), free(pack);
}

typedef struct { Pack *pack; const char *folder; int order, depth; } Walk;
static void walk(void *of, const char *name, int is_folder, uint64_t size) {
  Walk *at = of;
  char path[PATH_ROOM];
  if (name[0] == '.' || snprintf(path, sizeof path, "%s/%s", at->folder, name) >= (int)sizeof path) return;
  if (!is_folder) { if (size <= MOST_FILE) add(at->pack, path, at->order); return; }
  Walk inside = {at->pack, path, at->order, at->depth + 1};
  if (at->depth < 12) pack_each(path, walk, &inside);
}

// A .zip's list of files is at its end. With 64 bits where a pack passes 4 GB or 65,535 files.
static int list_zip(Pack *pack, const char *path, int order) {
  enum { END = 22, TAIL = END + 65535 + 20 };
  FILE *file = pack_open(path);
  uint8_t *tail = malloc(TAIL), *list = 0, end64[56];
  int found = 0;
  if (!file || !tail || fseeko(file, 0, SEEK_END)) goto done;
  int64_t size = ftello(file), from = size > TAIL ? size - TAIL : 0, read = size - from, at = read - END;
  if (fseeko(file, from, SEEK_SET) || fread(tail, 1, (size_t)read, file) != (size_t)read) goto done;
  while (at >= 0 && word(tail + at) != 0x06054b50) at--;
  if (at < 0) goto done;
  uint64_t count = half(tail + at + 10), bytes = word(tail + at + 12), start = word(tail + at + 16);
  if (at >= 20 && word(tail + at - 20) == 0x07064b50 && !fseeko(file, (int64_t)wide(tail + at - 12), SEEK_SET) && fread(end64, 1, 56, file) == 56 && word(end64) == 0x06064b50)
    count = wide(end64 + 32), bytes = wide(end64 + 40), start = wide(end64 + 48);
  if (bytes > 512u << 20 || start > (uint64_t)size || bytes > (uint64_t)size - start || !(list = malloc(bytes + 1))) goto done;
  if (fseeko(file, (int64_t)start, SEEK_SET) || fread(list, 1, bytes, file) != bytes) goto done;
  found = 1;
  uint64_t p = 0;
  for (uint64_t i = 0; i < count && p + 46 <= bytes && word(list + p) == 0x02014b50; i++) {
    const uint8_t *e = list + p;
    uint32_t name = half(e + 28), extra = half(e + 30), flags = half(e + 8), method = half(e + 10);
    if (p + 46 + name + extra + half(e + 32) > bytes) break;
    uint64_t packed = word(e + 20), whole = word(e + 24), place = word(e + 42);
    for (uint32_t x = 0; x + 4 <= extra;) {
      const uint8_t *field = e + 46 + name + x;
      uint32_t length = half(field + 2), used = 4;
      if (x + 4 + length > extra) break;
      if (half(field) == 1) {
        if (whole == 0xffffffff && used + 8 <= length + 4) whole = wide(field + used), used += 8;
        if (packed == 0xffffffff && used + 8 <= length + 4) packed = wide(field + used), used += 8;
        if (place == 0xffffffff && used + 8 <= length + 4) place = wide(field + used);
      }
      x += 4 + length;
    }
    char text[PATH_ROOM];
    if (name && name < sizeof text && !(flags & 1) && (method == 0 || method == 8) && packed <= MOST_FILE && whole <= MOST_FILE) {
      memcpy(text, e + 46, name), text[name] = 0;
      Entry *entry = add(pack, text, order);
      if (entry) entry->zip = pack->zips[order], entry->at = place, entry->packed = (uint32_t)packed, entry->whole = (uint32_t)whole, entry->method = (int)method;
    }
    p += 46 + name + extra + half(e + 32);
  }
done:
  if (file) fclose(file);
  free(tail), free(list);
  return found;
}

static int ends(const char *name, const char *with) {
  size_t a = strlen(name), b = strlen(with);
  if (a < b) return 0;
  for (size_t i = 0; i < b; i++) if (tolower((uint8_t)name[a - b + i]) != with[i]) return 0;
  return 1;
}

static int outdated(void *number) {
  pthread_mutex_lock(&lock);
  int is = *(unsigned *)number != wanted_serial;
  pthread_mutex_unlock(&lock);
  return is;
}

// Adds one pack's pictures to the list.
static TexturePackStatus open_source(Pack *pack, const char *name, int order, unsigned number) {
  char path[PATH_ROOM], unpacked[PATH_ROOM];
  const uint32_t before = pack->count;
  snprintf(path, sizeof path, "%s/%s", pack_folder(), name);
  int there = pack_kind(path), read = 1;
  if (!there) return TEXTURE_PACK_MISSING;
  if (there == PACK_IS_FOLDER) pack_each(path, walk, &(Walk){pack, path, order, 0});
  else if (ends(name, ".zip")) read = (pack->zips[order] = strdup(path)) && list_zip(pack, path, order);
  else if ((read = pack_unrar(path, unpacked, sizeof unpacked, outdated, &number))) pack_each(unpacked, walk, &(Walk){pack, unpacked, order, 0});
  return !read ? TEXTURE_PACK_UNREADABLE : pack->count > before ? TEXTURE_PACK_READY : TEXTURE_PACK_EMPTY;
}

// ---- The threads that read.
static uint8_t *bytes_of(const Entry *entry, size_t *size) {
  const char *zip = entry->zip;
  FILE *file = pack_open(zip ? zip : entry->path);
  uint8_t head[30], *packed = 0, *whole = 0;
  if (!file) return 0;
  if (!zip) {
    int64_t length = fseeko(file, 0, SEEK_END) ? 0 : ftello(file);
    if (length > 0 && length <= MOST_FILE && !fseeko(file, 0, SEEK_SET) && (whole = malloc((size_t)length)) && fread(whole, 1, (size_t)length, file) != (size_t)length) free(whole), whole = 0;
    *size = (size_t)length;
  } else if (!fseeko(file, (int64_t)entry->at, SEEK_SET) && fread(head, 1, 30, file) == 30 && word(head) == 0x04034b50 &&
             !fseeko(file, (int64_t)entry->at + 30 + half(head + 26) + half(head + 28), SEEK_SET) && (packed = malloc((size_t)entry->packed + 1)) &&
             fread(packed, 1, entry->packed, file) == entry->packed) {
    *size = entry->whole;
    if (!entry->method) { if (entry->packed == entry->whole) whole = packed, packed = 0; }
    else if ((whole = malloc((size_t)entry->whole + 1))) {
      z_stream z = {.next_in = packed, .avail_in = entry->packed, .next_out = whole, .avail_out = entry->whole};
      int good = inflateInit2(&z, -MAX_WBITS) == Z_OK && inflate(&z, Z_FINISH) == Z_STREAM_END && z.total_out == entry->whole;
      inflateEnd(&z);
      if (!good) free(whole), whole = 0;
    }
  }
  fclose(file), free(packed);
  return whole;
}

static void load(Entry *entry) {
  size_t size = 0;
  uint8_t *bytes = bytes_of(entry, &size);
  entry->rgba = bytes ? read_png(bytes, size, &entry->width, &entry->height) : 0;
  free(bytes);
  if (entry->rgba) {
    entry->levels = make_levels(entry->rgba, entry->width, entry->height);
    for (; size_held(entry) > MOST_PICTURE; entry->levels--) {  // Too large to send: the next smaller one is used.
      size_t first = (size_t)entry->width * entry->height * 4;
      if (entry->width > 1) entry->width /= 2;
      if (entry->height > 1) entry->height /= 2;
      memmove(entry->rgba, entry->rgba + first, (size_t)size_held(entry) + 64);
    }
    uint8_t *less = realloc(entry->rgba, (size_t)size_held(entry) + 4096);
    if (less) entry->rgba = less;
  }
  else fprintf(stderr, "texture pack: can't use %s (a PNG, not interlaced, up to %d pixels a side)\n", entry->path, MOST_SIDE);
}

static void say(TexturePackStatus status, int count) {
  atomic_store(&status_count, count), atomic_store(&status_now, status);
  atomic_fetch_add(&serial, 1);
}

static void build(void) {  // With the lock held, as it is again at the end.
  static Source opened[TEXTURE_PACKS_USED];  // One thread at a time is here.
  const unsigned number = wanted_serial;
  const int count = sources_count;
  memcpy(opened, sources, sizeof opened);
  building = 1;
  pthread_mutex_unlock(&lock);
  Pack *pack = count ? calloc(1, sizeof *pack) : 0;
  for (int i = 0; pack && i < count && !outdated(&(unsigned){number}); i++) {
    const uint32_t before = pack->count;
    opened[i].status = open_source(pack, opened[i].name, i, number);
    opened[i].pictures = (int)(pack->count - before);
  }
  if (pack && pack->count) qsort(pack->entries, pack->count, sizeof *pack->entries, by_picture);
  pack_clean();
  pthread_mutex_lock(&lock);
  building = 0, built_serial = number;
  if (pack && (number != wanted_serial || !pack->count)) pack->next = leaving, leaving = pack, pack = 0;
  pthread_cond_broadcast(&wake);
  if (number != wanted_serial) return;  // Others were chosen meanwhile.
  memcpy(sources, opened, sizeof sources);
  if (coming) coming->next = leaving, leaving = coming;
  coming = pack, coming_ready = 1;
  if (pack) atomic_store(&anything, 1);
  say(pack ? TEXTURE_PACK_READY : count ? sources[0].status : TEXTURE_PACK_OFF, pack ? (int)pack->count : 0);
  static const char *const what[] = {"", "", "", ", with nothing to use", ", as it isn't there", ", as it can't be read"};
  for (int i = 0; i < count; i++) fprintf(stderr, "texture pack %d: %s, %d pictures%s\n", i + 1, sources[i].name, sources[i].pictures, what[sources[i].status]);
}

static Pack *take_leaving(void) {
  for (Pack **at = &leaving; *at; at = &(*at)->next) if (!(*at)->reading) { Pack *pack = *at; *at = pack->next; return pack; }
  return 0;
}

static void *work(void *nothing) {
  pthread_mutex_lock(&lock);
  for (;;) {
    Pack *gone = take_leaving();
    if (gone) {
      pthread_mutex_unlock(&lock);
      free_pack(gone);
      pthread_mutex_lock(&lock);
    } else if (!building && built_serial != wanted_serial) build();
    else if (queue_from != queue_to && untaken < MOST_UNTAKEN) {
      Entry *entry = queue[queue_from++ % QUEUE];
      Pack *pack = entry->pack;
      pack->reading++;
      pthread_mutex_unlock(&lock);
      load(entry);
      pthread_mutex_lock(&lock);
      pack->reading--;
      if (pack == current) {
        entry->next = 0, *finished_end = entry, finished_end = &entry->next;
        if (entry->rgba) untaken += size_held(entry);
      } else pthread_cond_broadcast(&wake);
    } else pthread_cond_wait(&wake, &lock);
  }
  return nothing;
}

// ---- The options' side.
typedef struct { char (*names)[TEXTURE_PACK_NAME]; int count, most; } Found;
static void found(void *of, const char *name, int is_folder, uint64_t size) {
  Found *f = of;
  (void)size;
  // A folder whose name begins with _ is the player's to work in.
  if (name[0] == '.' || name[0] == '_' || strlen(name) >= TEXTURE_PACK_NAME || f->count == f->most || (!is_folder && !ends(name, ".zip") && !ends(name, ".rar"))) return;
  snprintf(f->names[f->count++], TEXTURE_PACK_NAME, "%s", name);
}
static int by_name(const void *a, const void *b) {
  const char *x = a, *y = b;
  while (*x && tolower((uint8_t)*x) == tolower((uint8_t)*y)) x++, y++;
  int order = tolower((uint8_t)*x) - tolower((uint8_t)*y);
  return order ? order : strcmp(a, b);
}
int texture_pack_list(char names[][TEXTURE_PACK_NAME], int most) {
  Found f = {names, 0, most};
  pack_each(pack_folder(), found, &f);
  qsort(names, (size_t)f.count, sizeof names[0], by_name);
  return f.count;
}

void texture_pack_choose(const char *names) {
  pthread_mutex_lock(&lock);
  if (strcmp(names, wanted)) {
    snprintf(wanted, sizeof wanted, "%s", names);
    wanted_serial++, sources_count = 0;
    for (const char *from = wanted; *from && sources_count < TEXTURE_PACKS_USED;) {
      size_t length = strcspn(from, (char[]){TEXTURE_PACK_BETWEEN, 0});
      Source *source = &sources[sources_count];
      if (length && length < sizeof source->name) {
        memcpy(source->name, from, length), source->name[length] = 0;
        source->status = TEXTURE_PACK_READING, source->pictures = 0;
        if (!strpbrk(source->name, "/\\:") && strcmp(source->name, "..")) sources_count++;
      }
      from += length + (from[length] != 0);
    }
    say(sources_count ? TEXTURE_PACK_READING : TEXTURE_PACK_OFF, 0);
    for (; started < WORKERS; started++) {
      pthread_t thread;
      if (pthread_create(&thread, 0, work, 0)) break;
      pthread_detach(thread);
    }
    pthread_cond_broadcast(&wake);
  }
  pthread_mutex_unlock(&lock);
}

void texture_pack_show(int on) { if (atomic_exchange(&showing, on) != on) atomic_fetch_add(&serial, 1); }
TexturePackStatus texture_pack_status(const char *name, int *pictures) {
  if (!name) {
    *pictures = atomic_load(&status_count);
    return (TexturePackStatus)atomic_load(&status_now);
  }
  TexturePackStatus status = TEXTURE_PACK_OFF;
  *pictures = 0;
  pthread_mutex_lock(&lock);
  for (int i = 0; i < sources_count; i++) if (!strcmp(sources[i].name, name)) status = sources[i].status, *pictures = sources[i].pictures;
  pthread_mutex_unlock(&lock);
  return status;
}
unsigned texture_pack_serial(void) { return atomic_load(&serial); }

// ---- The graphics side.
static uint32_t place(const Known *in, uint32_t size, uint64_t identity) {
  uint32_t at = (uint32_t)((identity * 11400714785074694791ull) >> 32) & (size - 1);
  while (in[at].entry && in[at].identity != identity) at = (at + 1) & (size - 1);
  return at;
}

static void remember(uint64_t identity, Entry *entry) {
  if ((known_count + 1) * 2 > known_room) {
    uint32_t size = known_room ? known_room * 2 : 1024;
    Known *more = calloc(size, sizeof *more);
    if (!more) return;
    for (uint32_t i = 0; i < known_room; i++) if (known[i].entry) more[place(more, size, known[i].identity)] = known[i];
    free(known), known = more, known_room = size;
  }
  uint32_t at = place(known, known_room, identity);
  if (!known[at].entry) known_count++;
  known[at] = (Known){identity, entry};
}

static void change_pack(void) {  // With the lock held.
  if (current) current->next = leaving, leaving = current;
  current = coming, coming = 0, coming_ready = 0;
  finished = 0, finished_end = &finished, queue_from = queue_to = 0, untaken = 0;
  if (known) memset(known, 0, known_room * sizeof *known);
  known_count = 0, held = 0, pack_number++;
  pthread_cond_broadcast(&wake);
}

static void let_go(unsigned frame) {
  while (held > MOST_HELD) {
    Entry *oldest = 0;
    for (uint32_t i = 0; i < current->count; i++) {
      Entry *e = &current->entries[i];
      if (e->state == READY && frame - e->used_frame > IDLE_FRAMES && (!oldest || e->used_frame < oldest->used_frame)) oldest = e;
    }
    if (!oldest) return;
    held -= size_held(oldest);
    free(oldest->rgba), oldest->rgba = 0, oldest->state = LET_GO;
  }
}

static void new_frame(unsigned frame) {
  last_frame = frame;
  if (shows != atomic_load(&showing)) {  // Off at once, and back on as many a frame as there is time for.
    shows = !shows, behind = shows;
    for (uint32_t i = 0; current && !shows && i < current->count; i++) current->entries[i].shown = 0;
  }
  pthread_mutex_lock(&lock);
  if (coming_ready) change_pack();
  uint64_t taken = 0, back = 0;
  while (finished && taken < TAKEN_A_FRAME) {
    Entry *entry = finished;
    if (!(finished = entry->next)) finished_end = &finished;
    entry->state = entry->rgba ? READY : FAILED;
    if (!entry->rgba) continue;
    entry->loads++, entry->used_frame = frame, entry->shown = shows;
    taken += size_held(entry);
  }
  held += taken;
  untaken -= taken;
  if (taken) pthread_cond_broadcast(&wake);
  pthread_mutex_unlock(&lock);
  if (!current) return;
  if (behind) {
    behind = 0;
    for (uint32_t i = 0; i < current->count; i++) {
      Entry *e = &current->entries[i];
      if (!e->loads || e->shown) continue;
      if (back >= TAKEN_A_FRAME) { behind = 1; break; }
      e->shown = 1, back += size_held(e);
    }
  }
  let_go(frame);
}

static Entry *known_entry(uint64_t identity) { return known_room ? known[place(known, known_room, identity)].entry : 0; }

uint64_t texture_pack_key(uint64_t identity) {
  if (!atomic_load_explicit(&anything, memory_order_relaxed)) return 0;
  unsigned frame = gx_frame_number();
  if (frame != last_frame) new_frame(frame);
  // With another pack every texture is looked at again.
  uint64_t key = pack_number * 0x9e3779b97f4a7c15ull;
  Entry *entry = current ? known_entry(identity) : 0;
  if (entry && entry->shown) key ^= ((uint64_t)(entry - current->entries) + 1) * 0xc2b2ae3d27d4eb4full ^ entry->loads * 0x165667b19e3779f9ull;
  return key;
}

static Entry *find(const TextureName *name) {
  uint32_t low = 0, high = current->count;
  while (low < high) { uint32_t middle = (low + high) / 2; if (current->entries[middle].name.picture < name->picture) low = middle + 1; else high = middle; }
  for (; low < current->count && current->entries[low].name.picture == name->picture; low++) {
    Entry *e = &current->entries[low];
    if ((e->any_palette || e->name.palette == name->palette) && e->name.width == name->width && e->name.height == name->height && e->name.format == name->format) return e;
  }
  return 0;
}

int texture_pack_dress(uint64_t identity, const uint8_t *data, uint32_t bytes, const uint8_t *palette, int format, int levels, uint8_t **picture, uint32_t *width, uint32_t *height) {
  (void)levels;
  if (!current) return 0;
  // Looked for while it doesn't show too, so that it does at once when asked to.
  Entry *entry = known_entry(identity);
  if (!entry) {
    TextureName name = {.width = (uint16_t)*width, .height = (uint16_t)*height, .format = (uint8_t)format};
    uint32_t shape = shape_of(&name);
    if (!(current->shapes[shape / 64] >> shape % 64 & 1)) return 0;
    name = texture_name(data, bytes, palette, format, *width, *height);
    if (!(entry = find(&name))) return 0;
    remember(identity, entry);
  }
  if (entry->state == WAITING || entry->state == LET_GO) {
    pthread_mutex_lock(&lock);
    if (queue_to - queue_from < QUEUE) entry->state = ASKED, queue[queue_to++ % QUEUE] = entry, pthread_cond_signal(&wake);
    pthread_mutex_unlock(&lock);
  }
  if (entry->state != READY || !entry->shown) return 0;
  entry->used_frame = last_frame;
  *picture = entry->rgba, *width = entry->width, *height = entry->height;
  return entry->levels;
}
