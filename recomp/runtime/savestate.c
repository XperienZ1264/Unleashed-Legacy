// Save states. A state is the game's memory, the processor, and every part of the console
// that keeps state of its own (each names it with STATE_KEEP), written to a file.
//
// The one hard part is the game's threads. Translated code runs on the host's stack, so a
// thread switched out is partly in host frames that no file can hold. So a state is only
// taken at a switch between threads (threads.c, load_context), and only when every thread
// the game's system lists was switched out by its own OSSaveContext: then each one's
// registers and where it resumes are in the game's memory, and nothing else is needed. A
// thread stopped by an interrupt resumes inside host frames (enter_exception), so a state
// waits until none is. Loading puts everything back, forgets every host stack, and loads
// the same context again: each thread then starts from its saved address, which is in the
// middle of a function, so the interpreter runs the rest of that function and of each
// caller as they return (thread_start), and every call they make runs translated as ever.
//
// Since nothing in a state is the host's, a state loads in another run, and after the game
// is translated again. The fps setting that matters is the game's own (its memory), so a
// state comes back at the rate it was taken at until the next scene asks again.
#ifndef NO_SAVESTATES  // Not in a release.
#include <errno.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sched.h>
#include <sys/stat.h>

#include "cpu.h"
#include "hardware.h"
#include "savestate.h"
#include "title.h"
#include "timeline.h"
#include "button_words.h"
#include "werehog_moves.h"

void load_context(void);
void threads_forget_hosts(void);
void graphics_hold(void);
void graphics_release(void);
uint64_t time_base(void);

#define MAX_KEPT 512
#define MAX_AFTER 32
typedef struct {
  const char *name;
  void *at;
  void **pointed;
  size_t bytes;
  void (*save)(void *to);
  void (*load)(const void *from);
} Kept;
static Kept kept[MAX_KEPT];
static int kept_count;
static void (*after[MAX_AFTER])(void);
static int after_count;

static void add(Kept entry) {
  if (kept_count == MAX_KEPT) {
    fprintf(stderr, "savestate: too many parts, %s is left out\n", entry.name);
    return;
  }
  kept[kept_count++] = entry;
}

void state_keep(const char *name, void *at, size_t bytes) { add((Kept){name, at, 0, bytes, 0, 0}); }
void state_keep_pointed(const char *name, void **at, size_t bytes) { add((Kept){name, 0, at, bytes, 0, 0}); }
void state_keep_custom(const char *name, size_t bytes, void (*save)(void *), void (*load)(const void *)) {
  add((Kept){name, 0, 0, bytes, save, load});
}
void state_after_load(void (*run)(void)) {
  if (after_count < MAX_AFTER) after[after_count++] = run;
}

// The game's memory and the processor, named like the rest.
STATE_KEEP(memory) {
  state_keep_pointed("memory.mem1", (void **)&mem1, MEM1_SIZE);
  state_keep_pointed("memory.mem2", (void **)&mem2, MEM2_SIZE);
  state_keep("memory.locked_cache", GUEST_BASE + LOCKED_CACHE_PHYSICAL, LOCKED_CACHE_SIZE);
  state_keep("cpu", (void *)&cpu, sizeof(Cpu));
}

enum { SLOTS = 4 };  // Enough to keep a few places to test from; more only get in the way.
volatile int savestate_wanted;
int savestate_loaded;
static _Atomic int wanted_slot = 1, selected = 1;
static uint64_t wanted_since;

// What the overlay shows for a moment after a key (video_menu.c).
static char notice[96];
static _Atomic uint64_t notice_at;
static void notify(const char *text) {
  snprintf(notice, sizeof notice, "%s", text);
  atomic_store(&notice_at, host_nanoseconds());
  fprintf(stderr, "savestate: %s\n", text);
}
const char *savestate_notice(uint64_t now) {
  uint64_t at = atomic_load(&notice_at);
  return at && now - at < 2500000000ull ? notice : 0;
}

void savestate_select(int slot) {
  if (slot < 1) slot = SLOTS;
  if (slot > SLOTS) slot = 1;
  atomic_store(&selected, slot);
  char text[64];
  snprintf(text, sizeof text, "Ranura %d", slot);
  notify(text);
}
int savestate_selected(void) { return atomic_load(&selected); }

void savestate_request(int what, int slot) {
  atomic_store(&wanted_slot, slot > 0 && slot <= SLOTS ? slot : atomic_load(&selected));
  wanted_since = 0;
  savestate_wanted = what;
}

// WII_RECOMP_SAVESTATE_TRACE=1 names each step of a load, to find one that goes wrong.
static void trace(const char *step, const char *name, int length) {
  static int on = -1;
  if (on < 0) on = getenv("WII_RECOMP_SAVESTATE_TRACE") != 0;
  if (on) fprintf(stderr, "savestate: %s %.*s\n", step, length, name), fflush(stderr);
}

static void path_of(int slot, char *path, size_t size) {
  const char *folder = getenv("WII_RECOMP_SAVESTATES");
  if (!folder) folder = "savestates";
  mkdir(folder, 0755);
  snprintf(path, size, "%s/%08x-%08x-%d.state", folder, title->title_high, title->title_low, slot);
}

static uint32_t thread_pc(uint32_t context) { return rd32(context + 0x198); }
static int real_code(uint32_t pc) { return pc >= 0x80003100u && pc < 0x81800000u && !(pc & 3); }

// Every thread the game lists was switched out by its own save, and the one loading now
// resumes at a real address: nothing waits in host frames.
static int quiet_moment(uint32_t loading) {
  enum { ACTIVE_THREADS = 0x800000dc, THREAD_NEXT_ACTIVE = 0x2fc, CONTEXT_STATE = 0x1a2, IN_EXCEPTION = 2, MOST = 1024 };
  if (!real_code(thread_pc(loading)) || (rd16(loading + CONTEXT_STATE) & IN_EXCEPTION)) return 0;
  uint32_t thread = rd32(ACTIVE_THREADS);
  for (int n = 0; n < MOST && thread >= 0x80000000u && thread < 0x94000000u; n++) {
    if (!real_code(thread_pc(thread)) || (rd16(thread + CONTEXT_STATE) & IN_EXCEPTION)) return 0;
    thread = rd32(thread + THREAD_NEXT_ACTIVE);
  }
  return 1;
}

static const char MAGIC[16] = "WIIRECOMP-STATE";
enum { VERSION = 1 };

// Through a buffer of our own: pages of the game's memory may be closed to reading, as a
// picture copy's are until the game reads them (gx_copy.c), and a read from here opens
// them as the game's would, where the system's write of the file would just fail.
static int put(FILE *file, const void *data, size_t bytes) {
  static uint8_t buffer[1 << 20];
  const uint8_t *from = data;
  while (bytes) {
    size_t part = bytes < sizeof buffer ? bytes : sizeof buffer;
    memcpy(buffer, from, part);
    if (fwrite(buffer, 1, part, file) != part) return 0;
    from += part, bytes -= part;
  }
  return 1;
}

static void save(int slot, uint32_t context) {
  dvd_settle();  // A read on its way is kept as an answered one.
  char path[4096], temporary[4120];
  path_of(slot, path, sizeof path);
  snprintf(temporary, sizeof temporary, "%s.new", path);
  FILE *file = fopen(temporary, "wb");
  if (!file) {
    notify("No se pudo guardar (no se pudo crear el archivo)");
    return;
  }
  setvbuf(file, 0, _IOFBF, 1 << 20);
  uint32_t header[4] = {VERSION, context, title->title_high, title->title_low};
  int ok = put(file, MAGIC, sizeof MAGIC) && put(file, header, sizeof header);
  uint8_t *scratch = 0;
  size_t scratch_bytes = 0;
  for (int i = 0; i < kept_count && ok; i++) {
    Kept *k = &kept[i];
    const void *data = k->at;
    if (k->pointed) data = *k->pointed;
    if (k->save) {
      if (scratch_bytes < k->bytes) scratch = realloc(scratch, scratch_bytes = k->bytes);
      memset(scratch, 0, k->bytes);
      k->save(scratch);
      data = scratch;
    }
    if (!data) continue;  // Not made in this run, such as a part never started.
    uint16_t name_bytes = (uint16_t)strlen(k->name);
    uint64_t bytes = k->bytes;
    ok = put(file, &name_bytes, 2) && put(file, k->name, name_bytes) && put(file, &bytes, 8) && put(file, data, k->bytes);
  }
  uint16_t end = 0;
  ok = ok && put(file, &end, 2);
  free(scratch);
  ok = fclose(file) == 0 && ok;
  remove(path);
  if (!ok || rename(temporary, path)) {
    fprintf(stderr, "savestate: writing %s failed: %s\n", path, strerror(errno));
    remove(temporary);
    notify("No se pudo guardar (error al escribir)");
    return;
  }
  char text[64];
  snprintf(text, sizeof text, "Guardado en la ranura %d", slot);
  notify(text);
}

static Kept *find(const char *name, size_t length) {
  for (int i = 0; i < kept_count; i++) if (strlen(kept[i].name) == length && !memcmp(kept[i].name, name, length)) return &kept[i];
  return 0;
}

// Reads the whole file before touching anything, so a bad one changes nothing.
static uint8_t *read_state(int slot, size_t *size) {
  char path[4096];
  path_of(slot, path, sizeof path);
  FILE *file = fopen(path, "rb");
  if (!file) return 0;
  fseek(file, 0, SEEK_END);
  long length = ftell(file);
  fseek(file, 0, SEEK_SET);
  uint8_t *data = length > 0 ? malloc((size_t)length) : 0;
  if (!data || fread(data, 1, (size_t)length, file) != (size_t)length) {
    free(data);
    fclose(file);
    return 0;
  }
  fclose(file);
  *size = (size_t)length;
  return data;
}

static void load(int slot) {
  dvd_settle();  // Or it would land in the loaded state.
  size_t size = 0;
  uint8_t *data = read_state(slot, &size);
  char text[96];
  if (!data) {
    snprintf(text, sizeof text, "La ranura %d esta vacia", slot);
    notify(text);
    return;
  }
  uint32_t header[4];
  if (size < sizeof MAGIC + sizeof header || memcmp(data, MAGIC, sizeof MAGIC)) {
    free(data);
    notify("Ese archivo no es un guardado rapido");
    return;
  }
  memcpy(header, data + sizeof MAGIC, sizeof header);
  if (header[0] != VERSION || header[2] != title->title_high || header[3] != title->title_low) {
    free(data);
    notify("Ese guardado es de otra version o de otro juego");
    return;
  }
  // Every entry is checked before any is loaded.
  size_t at = sizeof MAGIC + sizeof header;
  int entries = 0;
  for (;;) {
    if (at + 2 > size) goto damaged;
    uint16_t name_bytes;
    memcpy(&name_bytes, data + at, 2);
    at += 2;
    if (!name_bytes) break;
    uint64_t bytes;
    if (at + name_bytes + 8 > size) goto damaged;
    memcpy(&bytes, data + at + name_bytes, 8);
    at += name_bytes + 8;
    if (bytes > size - at) goto damaged;
    at += bytes;
    entries++;
  }
  at = sizeof MAGIC + sizeof header;
  int skipped = 0;
  for (int e = 0; e < entries; e++) {
    uint16_t name_bytes;
    memcpy(&name_bytes, data + at, 2);
    const char *name = (const char *)data + at + 2;
    uint64_t bytes;
    memcpy(&bytes, data + at + 2 + name_bytes, 8);
    const uint8_t *value = data + at + 2 + name_bytes + 8;
    at += 2 + name_bytes + 8 + bytes;
    Kept *k = find(name, name_bytes);
    trace("loading", name, name_bytes);
    if (!k || k->bytes != bytes) {
      fprintf(stderr, "savestate: %.*s left as it is (%s)\n", name_bytes, name, k ? "its size changed" : "not in this build");
      skipped++;
      continue;
    }
    if (k->load) k->load(value);
    else if (k->pointed && *k->pointed) memcpy(*k->pointed, value, bytes);
    else if (k->at) memcpy(k->at, value, bytes);
  }
  free(data);
  trace("worked out again", "", 0);
  for (int i = 0; i < after_count; i++) after[i]();
  werehog_advice_again();
  button_words_again();
  savestate_loaded = 1;
  snprintf(text, sizeof text, skipped ? "Cargada la ranura %d (%d partes no)" : "Cargada la ranura %d", slot, skipped);
  notify(text);
  trace("starting threads", "", 0);
  graphics_release();
  threads_forget_hosts();
  cpu.r[3] = header[1];
  load_context();  // Starts the context the state was taken at; doesn't return.
  return;
damaged:
  free(data);
  notify("El guardado esta danado");
}

void savestate_at_switch(void) {
  int what = savestate_wanted;
  uint32_t context = cpu.r[3];
  // A save needs every thread at rest. Usually the next switch or one soon after has that.
  // A game that never allows one says so rather than waiting forever.
  if (what == SAVESTATE_SAVE && !quiet_moment(context)) {
    uint64_t now = time_base();
    if (!wanted_since) wanted_since = now;
    if (now - wanted_since > 5ull * 60750000ull) {
      savestate_wanted = 0;
      notify("No se pudo guardar: el juego nunca quedo quieto");
    }
    return;
  }
  savestate_wanted = 0;
  int slot = atomic_load(&wanted_slot);
  graphics_hold();  // The graphics chip between two commands throughout.
  if (what == SAVESTATE_SAVE) save(slot, context);
  else if (what == SAVESTATE_LOAD) load(slot);  // Returns only if nothing was loaded.
  graphics_release();
}
#endif
