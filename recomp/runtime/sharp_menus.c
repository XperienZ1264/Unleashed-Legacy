// The world map's menus and the file select's frame, sharp (sharp_menus.h).
//
// The game goes on drawing everything itself, moving as it always did. Each picture it draws flat
// on those screens is redrawn three or four times as large (ui_sharp.c), which takes a moment, so
// it is done on threads of its own: the original shows until then, a few frames as a screen opens.
// The pictures with words (word_pictures_known.h) are drawn so on every screen, the stages' too.
// What was made is kept while there is room, for the next time.
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

#include "gx.h"
#include "options_menu.h"
#include "save_select.h"
#include "sharp_menus.h"
#include "sharp_words.h"
#include "timeline.h"
#include "ui_sharp.h"
#include "video_menu.h"
#include "word_pictures_known.h"

enum { LARGEST = 256, LARGEST_WORDS = 512, MOST = 256, MOST_THREADS = 8, FLAT = 0x1026 };
enum { EMPTY, WAITING, BEING_MADE, READY };
static const size_t MOST_BYTES = (size_t)400 << 20;

typedef struct {
  uint64_t hash;
  uint32_t width, height, times;
  int arcs;
  uint64_t words;  // The hash of one with words.
  _Atomic int state;
  uint8_t *from, *made;
  uint64_t used;
} Picture;
static Picture pictures[MOST];
static size_t bytes_kept;
static uint64_t uses;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t more = PTHREAD_COND_INITIALIZER;
static int threads;

// Which picture is at an address. On the drawing's thread alone.
static struct { uint32_t address; Picture *picture; uint64_t hash, words; int kind; } places[1024];
static _Atomic uint64_t arcs_at;  // When the arcs were last drawn.

// The sheets that are known, by what they hold, the same in every language: the arcs above, the ones
// below and the two of pieces that run along them, the frames of the map's labels, the arrows at the
// sides and the list of stages. The map's labels with a photograph have words, so are told by their look.
enum { NOTHING, ARCS_ABOVE, ARCS_BELOW, ARCS_PIECES, BALLOON, ARROWS, LIST, PHOTOGRAPHS };
static const struct { uint64_t hash; int kind; } sheets[] = {
  {0xb47de0d8fb73c943ull, ARCS_ABOVE}, {0xbe35fea3a2c67546ull, ARCS_BELOW}, {0x3e0cc06f5d3064faull, ARCS_PIECES}, {0xdf9cf3c8b8960736ull, ARCS_PIECES},
  {0xe3006148c7b287deull, BALLOON}, {0xb4c8a9de097e6331ull, ARROWS}, {0x4eafc543e643f1e6ull, LIST}};

static uint64_t hash_of(const uint8_t *p, size_t bytes) {
  uint64_t hash = 1469598103934665603ull;
  for (size_t i = 0; i < bytes; i++) hash = (hash ^ p[i]) * 0x100000001b3ull;
  return hash;
}

void sharp_menus_saw_arcs(void) { atomic_store(&arcs_at, host_nanoseconds()); }

int sharp_menus_on(void) {
  static int off = -1;
  if (off < 0) { const char *setting = getenv("WII_RECOMP_SHARP_MENUS"); off = setting && !strcmp(setting, "0"); }
  if (off) return 0;
  // The map, its panels, the list of stages and the notices over them all have the arcs above and below.
  const uint64_t ARCS_NS = 250000000ull;
  return save_select_there() || (video_settings_modern() && host_nanoseconds() - atomic_load(&arcs_at) < ARCS_NS);
}

static int wanted(void) { return gx.xf[FLAT] && sharp_menus_on(); }
static int words_wanted(void) {
  static int off = -1;
  if (off < 0) { const char *setting = getenv("WII_RECOMP_SHARP_LETTERS"); off = setting && !strcmp(setting, "0"); }
  return !off && video_settings_modern();
}
static int has_words(uint64_t hash) {
  size_t low = 0, high = sizeof word_pictures / sizeof *word_pictures;
  while (low < high) {
    const size_t middle = (low + high) / 2;
    if (word_pictures[middle] == hash) return 1;
    if (word_pictures[middle] < hash) low = middle + 1; else high = middle;
  }
  return 0;
}
static uint32_t times_now(void) { return video_settings_area_height() > 1100 ? 4 : 3; }

static void *work(void *unused) {
  (void)unused;
  pthread_mutex_lock(&lock);
  for (;;) {
    Picture *next = 0;
    for (int i = 0; i < MOST && !next; i++) if (pictures[i].state == WAITING) next = &pictures[i];
    if (!next) { pthread_cond_wait(&more, &lock); continue; }
    next->state = BEING_MADE;
    pthread_mutex_unlock(&lock);
    size_t size = (size_t)next->width * next->height * next->times * next->times * 4;
    uint8_t *made = malloc(size);
    const int written = made && next->words && sharp_words_write(next->words, next->width, next->height, next->times, made);
    int done = written || made && (next->arcs ? ui_sharp_arcs : ui_sharp_enlarge)(next->from, (int)next->width, (int)next->height, (int)next->times, made);
    if (done && !written && !next->arcs) ui_sharp_labels(next->from, (int)next->width, (int)next->height, (int)next->times, made);
    if (done && !written && next->words) sharp_words_star(next->words, next->width, next->times, made);
    pthread_mutex_lock(&lock);
    free(next->from), next->from = 0;
    if (!done) { free(made); next->hash = 0, next->state = EMPTY; continue; }
    next->made = made, bytes_kept += size;
    atomic_store(&next->state, READY);
  }
  return 0;
}

// With the lock held. Where a new one goes: the one longest unused makes room.
static Picture *room_for(size_t size) {
  for (;;) {
    Picture *empty = 0, *oldest = 0;
    for (int i = 0; i < MOST; i++) {
      Picture *p = &pictures[i];
      if (p->state == EMPTY) { if (!empty) empty = p; }
      else if (p->state == READY && (!oldest || p->used < oldest->used)) oldest = p;
    }
    if (empty && (bytes_kept + size <= MOST_BYTES || !oldest)) return empty;
    if (!oldest) return 0;
    bytes_kept -= (size_t)oldest->width * oldest->height * oldest->times * oldest->times * 4;
    free(oldest->made), oldest->made = 0, oldest->hash = 0, oldest->state = EMPTY;
  }
}

static void start_threads(void) {
  if (threads) return;
  long processors = sysconf(_SC_NPROCESSORS_ONLN);
  int count = processors > MOST_THREADS + 2 ? MOST_THREADS : processors > 4 ? (int)processors - 3 : 1;
  for (int i = 0; i < count; i++) {
    pthread_t thread;
    if (!pthread_create(&thread, 0, work, 0)) pthread_detach(thread), threads++;
  }
}

static int place_of(uint32_t address) {
  uint32_t at = (address >> 5) * 2654435761u >> 22;
  for (int step = 0; step < 16; step++) {
    int i = (int)((at + (uint32_t)step) & 1023);
    if (!places[i].address || places[i].address == address) return i;
  }
  return (int)at;
}

// The large one of these pixels, or 0 with it asked for.
static Picture *large_one(uint32_t address, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, int is_arcs) {
  const int now_at = place_of(address);
  const uint64_t words = places[now_at].address == address ? places[now_at].words : 0;
  uint64_t hash = hash_of(rgba, (size_t)width * height * 4) ^ ((uint64_t)width << 40) ^ ((uint64_t)height << 20) ^ times;
  if (!hash) hash = 1;
  pthread_mutex_lock(&lock);
  Picture *found = 0;
  for (int i = 0; i < MOST && !found; i++) if (pictures[i].state != EMPTY && pictures[i].hash == hash) found = &pictures[i];
  if (!found && (found = room_for((size_t)width * height * times * times * 4))) {
    const size_t bytes = (size_t)width * height * 4;
    found->from = malloc(bytes);
    if (found->from) {
      memcpy(found->from, rgba, bytes);
      found->hash = hash, found->width = width, found->height = height, found->times = times, found->arcs = is_arcs, found->words = words;
      start_threads();
      found->state = WAITING;
      pthread_cond_signal(&more);
    } else found = 0;
  }
  if (found) found->used = ++uses;
  int at = place_of(address);
  places[at].address = address, places[at].picture = found, places[at].hash = found ? found->hash : 0;
  pthread_mutex_unlock(&lock);
  return found && atomic_load(&found->state) == READY ? found : 0;
}

uint64_t sharp_menus_key(uint32_t address) {
  int at = place_of(address);
  if (places[at].address == address && (places[at].kind == ARCS_ABOVE || places[at].kind == ARCS_BELOW)) atomic_store(&arcs_at, host_nanoseconds());
  if (!wanted() && !(places[at].address == address && places[at].words && words_wanted())) return 0;
  const Picture *p = places[at].address == address ? places[at].picture : 0;
  int ready = p && p->hash == places[at].hash && atomic_load(&p->state) == READY;
  return (uint64_t)(ready ? 2 : 1) * 0xd6e8feb86659fd93ull ^ (uint64_t)times_now() << 56;
}

void sharp_menus_see(uint32_t address, const uint8_t *source, uint32_t bytes, uint32_t width, uint32_t height) {
  if (width < 16 || height < 16 || width > LARGEST_WORDS || height > LARGEST) return;
  const int at = place_of(address);
  const uint64_t hash = words_wanted() ? hash_of(source, bytes) : 0, words = hash && has_words(hash) ? hash : 0;
  if (words && places[at].address != address) memset(&places[at], 0, sizeof places[at]), places[at].address = address;
  if (places[at].address == address) places[at].words = words;
}
static int words_at(uint32_t address) {
  const int at = place_of(address);
  return places[at].address == address && places[at].words && words_wanted();
}

int sharp_menus_dress(uint32_t address, const uint8_t *source, uint32_t bytes, uint8_t **rgba, uint32_t *width, uint32_t *height) {
  const int words = words_at(address);
  if ((*width > LARGEST && !words) || *height > LARGEST) return 0;
  int kind = NOTHING, at = place_of(address);
  if (*width >= 64 && *height >= 64) {
    const uint64_t hash = hash_of(source, bytes);
    for (size_t i = 0; i < sizeof sheets / sizeof sheets[0]; i++) if (sheets[i].hash == hash) kind = sheets[i].kind;
    if (!kind && ui_sharp_is_labels(*rgba, (int)*width, (int)*height)) kind = PHOTOGRAPHS;
  }
  if (kind || places[at].address == address) places[at].address = address, places[at].kind = kind;
  if (kind == ARCS_ABOVE || kind == ARCS_BELOW) atomic_store(&arcs_at, host_nanoseconds());
  if (!wanted() && !words) return 0;
  const Picture *p = large_one(address, *rgba, *width, *height, times_now(), kind >= ARCS_ABOVE && kind <= ARCS_PIECES);
  if (!p) return 0;
  *rgba = p->made, *width *= p->times, *height *= p->times;
  return 1;
}

int sharp_menus_enlarge(uint32_t address, const uint8_t *rgba, uint32_t width, uint32_t height, uint32_t times, uint8_t *out) {
  if (!wanted() && !words_at(address)) return 0;
  const Picture *p = large_one(address, rgba, width, height, times, 0);
  if (!p) return 0;
  memcpy(out, p->made, (size_t)width * height * times * times * 4);
  return 1;
}
