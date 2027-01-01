// "SSonic" for Sonic Unleashed (super_sonic.h): the game's Super Sonic, whom it only has in its last fight, in the place of
// the Sonic of its daytime stages.
//
// Both are folders of the same shape on the player's own disc (cmn_sv_sonic.onz and ssonic_always.onz), and their models have
// the same 55 bones by the same names, so every movement of Sonic's is good for the other as it is. When the game opens
// Sonic's folder, already in its memory, his model and its textures are written over with the other's. They take no more room
// than his did, but for the eyes, which are made here of 16 bits a point like his, for the 32 they have.
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cpu.h"
#include "disc_pack.h"
#include "guest_memory.h"
#include "gx.h"
#include "options_menu.h"
#include "save_select.h"
#include "movement_file.h"
#include "super_change.h"
#include "super_flight.h"
#include "modern_face.h"
#include "super_idle.h"
#include "super_victory.h"
#include "super_wall.h"
#include "super_sonic.h"
#include "video_menu.h"

enum { FIRST = 8, ENTRY = 64, NAME = 56, MOST_FILES = 400, MOST_BYTES = 8 << 20 };
enum { EFFECTS_PLACE = 4, EFFECTS_ROOM = 0x40000 };
enum { TEXTURE_AT = 32, FORMAT_AT = 27, RGB565 = 4, RGB5A3 = 5, RGBA8 = 6, CMPR = 14 };  // In a texture's file, which starts with 32 bytes about it.

static void put_little(uint8_t *p, uint32_t v) { p[0] = (uint8_t)v, p[1] = (uint8_t)(v >> 8), p[2] = (uint8_t)(v >> 16), p[3] = (uint8_t)(v >> 24); }
static uint32_t up32(uint32_t v) { return (v + 31) & ~31u; }

// What a folder has by that name: its entry, or 0.
static uint8_t *entry_of(uint8_t *folder, const char *name) {
  if (memcmp(folder, "one.", 4)) return 0;
  const uint32_t files = disc_little(folder + 4);
  for (uint32_t i = 0; i < files && i < MOST_FILES; i++) if (!strncmp((const char *)folder + FIRST + i * ENTRY, name, NAME)) return folder + FIRST + i * ENTRY;
  return 0;
}
static uint8_t *file_of(uint8_t *folder, const char *name, uint32_t *size) {
  uint8_t *entry = folder ? entry_of(folder, name) : 0;
  if (!entry || disc_little(entry + NAME) > MOST_BYTES) return 0;
  if (size) *size = disc_little(entry + NAME + 4);
  return folder + disc_little(entry + NAME);
}

// A texture of 32 bits a point as one of 16: in both the points go in squares of 4 by 4.
static uint32_t halved(uint8_t *to, const uint8_t *from, uint32_t size) {
  const uint32_t squares = (size - TEXTURE_AT) / 64;
  memcpy(to, from, TEXTURE_AT);
  to[FORMAT_AT] = RGB5A3;
  put_little(to + 20, squares * 32 + 8);
  for (uint32_t s = 0; s < squares; s++) for (int i = 0; i < 16; i++) {
    const uint8_t *in = from + TEXTURE_AT + s * 64, a = in[i * 2], r = in[i * 2 + 1], g = in[32 + i * 2], b = in[33 + i * 2];
    const uint32_t point = a >= 0xf0 ? 0x8000u | (uint32_t)(r >> 3) << 10 | (uint32_t)(g >> 3) << 5 | b >> 3 : (uint32_t)(a >> 5) << 12 | (uint32_t)(r >> 4) << 8 | (uint32_t)(g >> 4) << 4 | b >> 4;
    uint8_t *out = to + TEXTURE_AT + s * 32 + i * 2;
    out[0] = (uint8_t)(point >> 8), out[1] = (uint8_t)point;
  }
  return TEXTURE_AT + squares * 32;
}

// ---- What is Sonic's blue, in gold: the ball he rolls into, and the rings, lines and waves of his own effects. A point is
// changed by as much as its blue is over its red, so greys, whites and warm colors are left alone.
static void gild(int *r, int *g, int *b) {
  const int over = *b - *r;
  if (over <= 0) return;
  const int gold = *b * 85 / 100, much = over * 4 < *b ? over * 4 : *b;
  if (gold > *g) *g += (gold - *g) * much / *b;
  const int red = *r;
  *r = *b, *b = red;
}
static uint32_t gild_565(uint32_t point) {
  int r = (int)(point >> 11) * 255 / 31, g = (int)(point >> 5 & 63) * 255 / 63, b = (int)(point & 31) * 255 / 31;
  gild(&r, &g, &b);
  return (uint32_t)(r * 31 / 255) << 11 | (uint32_t)(g * 63 / 255) << 5 | (uint32_t)(b * 31 / 255);
}
static uint32_t gild_5a3(uint32_t point) {
  const int full = (point & 0x8000) != 0, most = full ? 31 : 15, bits = full ? 5 : 4;
  int r = (int)(point >> 2 * bits & most) * 255 / most, g = (int)(point >> bits & most) * 255 / most, b = (int)(point & most) * 255 / most;
  gild(&r, &g, &b);
  return (point & (full ? 0x8000u : 0x7000u)) | (uint32_t)(r * most / 255) << 2 * bits | (uint32_t)(g * most / 255) << bits | (uint32_t)(b * most / 255);
}
// A compressed square has two colors, and which is the larger number says how the points between them are read: it is kept so.
static void colored_square(uint8_t *p, uint32_t (*color)(uint32_t)) {
  const uint32_t a = (uint32_t)p[0] << 8 | p[1], b = (uint32_t)p[2] << 8 | p[3];
  uint32_t first = color(a), second = color(b), flip = 0;
  if (a > b) {
    if (first == second) memset(p + 4, 0, 4);
    if (first < second) flip = 0xff;
  } else if (first > second) flip = 1;
  if (flip) {
    const uint32_t was = first;
    first = second, second = was;
    for (int i = 4; i < 8; i++) for (int at = 0; at < 8; at += 2) if (flip == 0xff || !(p[i] >> at & 2)) p[i] ^= (uint8_t)(1 << at);
  }
  p[0] = (uint8_t)(first >> 8), p[1] = (uint8_t)first, p[2] = (uint8_t)(second >> 8), p[3] = (uint8_t)second;
}
static void gild_points(uint8_t *p, uint32_t bytes, int format) {
  if (format == CMPR) for (uint32_t i = 0; i + 8 <= bytes; i += 8) colored_square(p + i, gild_565);
  if (format == RGB565 || format == RGB5A3) for (uint32_t i = 0; i + 2 <= bytes; i += 2) {
    const uint32_t was = (uint32_t)p[i] << 8 | p[i + 1], point = format == RGB565 ? gild_565(was) : gild_5a3(was);
    p[i] = (uint8_t)(point >> 8), p[i + 1] = (uint8_t)point;
  }
  if (format == RGBA8) for (uint32_t i = 0; i + 64 <= bytes; i += 64) for (int j = 0; j < 32; j += 2) {
    int r = p[i + j + 1], g = p[i + j + 32], b = p[i + j + 33];
    gild(&r, &g, &b);
    p[i + j + 1] = (uint8_t)r, p[i + j + 32] = (uint8_t)g, p[i + j + 33] = (uint8_t)b;
  }
}
// The textures in a file of effects or of one texture: each "GVRT", how much follows, its format and its size, and its points.
static int gild_all(uint8_t *file, uint32_t size) {
  int done = 0;
  for (uint32_t at = 0; at + 16 <= size; at += 4) {
    if (memcmp(file + at, "GVRT", 4)) continue;
    const uint32_t bytes = disc_little(file + at + 4);
    if (bytes < 8 || bytes > size - at - 8) continue;
    gild_points(file + at + 16, bytes - 8, file[at + 11]);
    done++, at += 4 + bytes;
  }
  return done;
}

// The first textures of Sonic's folder become the other's, by their names, one after another from where the first was.
static int dress(uint8_t *textures, uint32_t room, uint8_t *from) {
  const uint32_t files = disc_little(textures + 4), count = disc_little(from + 4);
  uint32_t at = files && files < MOST_FILES ? disc_little(textures + FIRST + NAME) : 0;
  uint32_t total = at;
  if (!at || !count || count > files) return 0;
  for (int writes = 0; writes < 2; writes++) {  // It is measured first: nothing is touched unless all of it is good.
    uint32_t to = at;
    for (uint32_t i = 0; i < count; i++) {
      const uint8_t *entry = from + FIRST + i * ENTRY, *file = from + disc_little(entry + NAME);
      const uint32_t size = disc_little(entry + NAME + 4), halves = file[FORMAT_AT] == RGBA8, will = halves ? TEXTURE_AT + (size - TEXTURE_AT) / 2 : size;
      if (writes) {
        uint8_t *mine = textures + FIRST + i * ENTRY;
        memcpy(mine, entry, NAME);
        put_little(mine + NAME, to), put_little(mine + NAME + 4, will);
        if (halves) halved(textures + to, file, size); else memcpy(textures + to, file, size);
      }
      to += up32(will);
    }
    total = to;
    if (!writes && total > room) return 0;
  }
  // Those that are left keep their names, for whoever asks, with nothing of theirs moved over: they all are the first one.
  for (uint32_t i = count; i < files; i++) memcpy(textures + FIRST + i * ENTRY + NAME, textures + FIRST + NAME, 8);
  return 1;
}

// ---- His quills. The bones are the same, but his stand up at rest where Sonic's hang, and Sonic's movements would lay them
// down. The game's own movements for him all have his quills wave the same way, once a second as he floats and three times in
// his boost. That is read from them, and written over what Sonic's movement says of those twelve bones.
enum { BONES = 55, FIRST_QUILL = 9, QUILLS = 12, WAVE_STEPS = 30, MODEL_NODES = 4, MODEL_POSE = 232, MODEL_MOVEMENT = 280, POSE_BYTES = 40, POSE_TURN = 12 };
enum { GNO_START = 32 };
static float idle_wave[WAVE_STEPS + 1][QUILLS][4], boost_wave[WAVE_STEPS + 1][QUILLS][4];
static int waves;

static int read_wave(const uint8_t *file, uint32_t size, float wave[WAVE_STEPS + 1][QUILLS][4]) {
  if (!file || size < 256 || memcmp(file, "OPT", 3) || big32(file + MOVE_HEAD + MOVE_BONES) != BONES) return 0;
  const uint32_t shift = big32(file + MOVE_WAS_AT) - MOVE_HEAD, turns = big32(file + MOVE_HEAD + MOVE_TURNS) - shift;
  const float last = (float)big16(file + MOVE_HEAD + MOVE_LAST);
  if (turns > size - BONES * 4) return 0;
  for (uint32_t i = 0; i < QUILLS; i++) {
    const uint32_t at = big32(file + turns + (FIRST_QUILL + i) * 4) - shift;
    if (at >= size) return 0;
    for (int step = 0; step <= WAVE_STEPS; step++) if (!turn_at(file + at, file + size, last * (float)step / WAVE_STEPS, wave[step][i])) return 0;
  }
  return 1;
}
static void learn_quills(uint8_t *super) {
  uint8_t *moves = file_of(file_of(super, "ssonic_motion.one", 0), "ssonic_motion_default.one", 0);
  uint32_t idle_size = 0, boost_size = 0;
  const uint8_t *idle = file_of(moves, "Ssonic_idle.gom", &idle_size), *boost = file_of(moves, "Ssonic_boostF.gom", &boost_size);
  uint32_t victory_size = 0;
  const uint8_t *victory = file_of(moves, "Ssonic_result.gom", &victory_size);
  super_victory_learn(victory, victory_size);
  super_flight_learn(boost, boost_size);
  if (waves) return;
  waves = read_wave(idle, idle_size, idle_wave) && read_wave(boost, boost_size, boost_wave);
  fprintf(stderr, "super sonic: how his quills wave %s\n", waves ? "is known" : "can't be read");
}

// ---- The modern Sonic's looks, for when Super Sonic runs out of rings in the middle of a stage. What is in the game's
// memory for him is as in his file, with where the file is added to each of its pointers, so the port can have another ready
// in the memory it keeps for him, and which of the two is drawn is a matter of what the game's model points to. The
// textures it holds are a list with how many there are and where. All that is known of this is kept there too, so that a
// saved state brings it back.
enum { PLAIN_MODEL = 0x1000, PLAIN_TEXTURES = 0x30000, PLAIN_BALL = 0x90000, PLAIN_EFFECTS = 0xa0000, PLAIN_EFFECTS_ROOM = 0x100000 };
enum { KNOWN, SUPER_OBJECT, SUPER_LIST, SUPER_NAMES, SUPER_COUNT, PLAIN_OBJECT, PLAIN_LIST, PLAIN_NAMES, PLAIN_COUNT, PLAIN_POINTS, LOOKS_SUPER, BALL_AT, BALL_SIZE, EFFECTS_AT, EFFECTS_SIZE, KEPT_WORDS };
enum { KNOWN_MARK = 0x534c4f4b, MOST_TEXTURES = 16, HELD_WORDS = 16, MODEL_LIST = 8, MODEL_NAMES = 12, MODEL_COUNT = 452, MODEL_HELD = 456 };
static void put_big(uint8_t *p, uint32_t v) { p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v; }
static uint32_t word_at(uint32_t address) { const uint8_t *p = host(address); return p ? big32(p) : 0; }
static void set_word(uint32_t address, uint32_t v) { uint8_t *p = host(address); if (p) put_big(p, v); }
static uint32_t kept(int which) { return word_at(SUPER_SONIC_PLAIN + (uint32_t)which * 4); }
static void keep(int which, uint32_t v) { set_word(SUPER_SONIC_PLAIN + (uint32_t)which * 4, v); }
// The number in the names of the files of the stage being played: by day of two digits, and by night with 100 more.
static uint32_t stage_number(void) { return word_at(0x80792830u); }
int super_sonic_away(void) { return stage_number() % 100 == 75; }
int super_sonic_in(void) { return kept(KNOWN) == KNOWN_MARK; }

// Where a part of a model's file begins, or 0.
static uint32_t part_of(const uint8_t *file, uint32_t size, const char *name) {
  for (uint32_t at = 0; at + 16 < size; at += 8 + disc_little(file + at + 4)) {
    if (!memcmp(file + at, name, 4)) return at;
    if (!disc_little(file + at + 4)) break;
  }
  return 0;
}
// What a model of the game's points to, of a file that is at `at`: its object, its list of textures and the names of its bones.
static int points_of(const uint8_t *file, uint32_t size, uint32_t at, uint32_t to[4]) {
  const uint32_t object = part_of(file, size, "NGOB"), list = part_of(file, size, "NGTL"), names = part_of(file, size, "NGNN");
  if (!object || !list || !names) return 0;
  to[0] = at + GNO_START + big32(file + object + 8), to[1] = at + GNO_START + big32(file + list + 8), to[2] = at + GNO_START + big32(file + names + 8);
  if (GNO_START + big32(file + list + 8) + 8 > size) return 0;
  to[3] = big32(file + GNO_START + big32(file + list + 8));
  return to[3] && to[3] <= MOST_TEXTURES;
}
// `his` is Super Sonic's file, which is in the game's memory at `at`. The rest is the modern Sonic's own.
static int keep_plain(const uint8_t *his, uint32_t his_size, uint32_t at, const uint8_t *plain, uint32_t size, uint8_t *textures, uint32_t room, uint32_t ball_at, const uint8_t *ball, uint32_t ball_size) {
  uint32_t super[4], mine[4];
  uint8_t *all = host(SUPER_SONIC_PLAIN);
  keep(KNOWN, 0);
  if (!all || size > PLAIN_TEXTURES - PLAIN_MODEL || room > PLAIN_BALL - PLAIN_TEXTURES || ball_size > PLAIN_EFFECTS - PLAIN_BALL) return 0;
  const uint32_t model_at = SUPER_SONIC_PLAIN + PLAIN_MODEL, moved = part_of(plain, size, "NOF0");
  if (!points_of(his, his_size, at, super) || !points_of(plain, size, model_at, mine) || !moved) return 0;
  uint8_t *model = all + PLAIN_MODEL, *points = all + KEPT_WORDS * 4;
  memcpy(model, plain, size);
  for (uint32_t i = 0; i < big32(plain + moved + 8); i++) {
    if (moved + 20 + i * 4 > size) return 0;
    const uint32_t word = GNO_START + big32(plain + moved + 16 + i * 4);
    if (word + 4 > size) return 0;
    put_big(model + word, big32(plain + word) + model_at + GNO_START);
  }
  memcpy(all + PLAIN_TEXTURES, textures, room), memcpy(all + PLAIN_BALL, ball, ball_size);
  const uint32_t entries = part_of(plain, size, "NGTL") + 16;
  for (uint32_t i = 0; i < mine[3]; i++) {
    const uint32_t name = GNO_START + big32(plain + entries + i * 20 + 4);
    uint32_t bytes = 0;
    const uint8_t *file = name < size ? file_of(textures, (const char *)plain + name, &bytes) : 0;
    if (!file || bytes <= TEXTURE_AT) return 0;
    const uint32_t kind = file[FORMAT_AT], wide = big16(file + 28), high = big16(file + 30), data = SUPER_SONIC_PLAIN + PLAIN_TEXTURES + (uint32_t)(file - textures) + TEXTURE_AT;
    const uint32_t square = kind == CMPR ? 64 : 16, loads = kind == CMPR ? 0 : kind == RGBA8 ? 3 : 2;
    const uint32_t held[HELD_WORDS] = {i, 0, kind, wide << 16 | high, 0x1d5, 0, (wide - 1) | (high - 1) << 10 | kind << 20, (data & 0x3fffffff) >> 5, 0, kind, 0, wide * high / square << 16 | loads << 8 | 2, data, i, 0, 0};
    if ((data & 31) || (kind != CMPR && kind != RGBA8 && kind != RGB5A3 && kind != RGB565)) return 0;
    for (int w = 0; w < HELD_WORDS; w++) put_big(points + (i * HELD_WORDS + (uint32_t)w) * 4, held[w]);
  }
  for (int i = 0; i < 4; i++) keep(SUPER_OBJECT + i, super[i]), keep(PLAIN_OBJECT + i, mine[i]);
  keep(PLAIN_POINTS, SUPER_SONIC_PLAIN + KEPT_WORDS * 4), keep(LOOKS_SUPER, 1), keep(BALL_AT, ball_at), keep(BALL_SIZE, ball_size);
  keep(KNOWN, KNOWN_MARK);
  return 1;
}
// The textures of a file, as they were or in gold, where the game has them. It copies those of the effects to a place of its
// own as it takes them in and uses the file's for other things, so each is looked for by what it holds now, and nothing is
// written where that isn't found. The places are kept beside the rest, for the next change and for saved states.
enum { PLACES = SUPER_SONIC_KEPT + 1024, MOST_PLACES = 32, BALL_PLACES = 0, EFFECTS_PLACES = 8, GAME_FROM = 0x90000000, GAME_TO = 0x93400000, PROBE = 32 };
static void forget_places(void) { for (uint32_t i = 0; i < MOST_PLACES; i++) set_word(PLACES + i * 4, 0); }
static void paint(uint32_t at, uint32_t from, uint32_t size, int gold, uint32_t place) {
  typedef struct { uint8_t *now, *next; uint32_t bytes, probe, place; } Texture;
  Texture missing[MOST_PLACES];
  int lost = 0;
  const uint8_t *was = host(from);
  if (!at || !was) return;
  for (uint32_t i = 0; i + 16 <= size && place < MOST_PLACES; i += 4) {
    if (memcmp(was + i, "GVRT", 4)) continue;
    uint32_t bytes = disc_little(was + i + 4);
    if (bytes < 8 + PROBE || bytes > size - i - 8) continue;
    const uint32_t words = PLACES + place++ * 4, format = was[i + 11], first = at + i + 16;
    const uint8_t *points = was + i + 16;
    i += 4 + bytes, bytes -= 8;
    uint8_t *plain = malloc(bytes), *golden = malloc(bytes);
    if (plain && golden) memcpy(plain, points, bytes), memcpy(golden, points, bytes), gild_points(golden, bytes, (int)format);
    if (!plain || !golden || !memcmp(plain, golden, bytes)) { free(plain), free(golden); continue; }
    Texture t = {gold ? plain : golden, gold ? golden : plain, bytes, 0, words};
    const uint32_t known = word_at(words) ? word_at(words) : first;
    uint8_t *to = host(known);
    // The ball's file is used where it is; the effects' is only where they came from.
    if ((word_at(words) || at == kept(BALL_AT)) && to && host(known + bytes) && !memcmp(to, t.now, bytes)) {
      memcpy(to, t.next, bytes), set_word(words, known);
      free(plain), free(golden);
      continue;
    }
    // The part of it with the most different bytes is what it is looked for by.
    int most = 0;
    for (uint32_t probe = 0; probe + PROBE <= bytes; probe += PROBE) {
      uint8_t seen[256] = {0};
      int different = 0;
      for (int k = 0; k < PROBE; k++) if (!seen[t.now[probe + k]]++) different++;
      if (different > most) most = different, t.probe = probe;
    }
    missing[lost++] = t;
  }
  uint64_t keys[MOST_PLACES];
  // Nearly every place begins with two bytes none of them has, and that is all there is to see of it: it is a whole
  // memory to go through as the stage's first picture waits.
  uint8_t begins[65536 / 8] = {0};
  for (int k = 0; k < lost; k++) memcpy(&keys[k], missing[k].now + missing[k].probe, 8), begins[(keys[k] & 0xffff) >> 3] |= (uint8_t)(1 << (keys[k] & 7));
  uint8_t *game = host(GAME_FROM);
  if (host(GAME_TO - 1) != game + (GAME_TO - 1 - GAME_FROM)) game = 0;  // Not in one piece: each place is asked for.
  // Only gold is looked for: what is Sonic's own could as well be another's.
  if (lost && !gold) for (uint32_t here = GAME_FROM; here < GAME_TO; here += PROBE) {
    uint8_t *p = game ? game + (here - GAME_FROM) : host(here);
    uint64_t key;
    if (!p) break;
    uint16_t two;
    memcpy(&two, p, 2);
    if (!(begins[two >> 3] >> (two & 7) & 1)) continue;
    memcpy(&key, p, 8);
    for (int k = 0; k < lost; k++) {
      const Texture *t = &missing[k];
      if (key != keys[k] || here - GAME_FROM < t->probe || here - t->probe + t->bytes > GAME_TO || memcmp(p - t->probe, t->now, t->bytes)) continue;
      if (here - t->probe >= at && here - t->probe < at + size) continue;  // What is left of the file.
      memcpy(p - t->probe, t->next, t->bytes), set_word(t->place, here - t->probe);
    }
  }
  for (int k = 0; k < lost; k++) {
    // Those the game had from another file it doesn't take in from this one, and they never were gold.
    if (!word_at(missing[k].place)) fprintf(stderr, "super sonic: a texture of %u bytes was left as it is\n", missing[k].bytes);
    free(missing[k].now), free(missing[k].next);
  }
}
void super_sonic_looks(int super) {
  if (!super_sonic_in() || kept(LOOKS_SUPER) == (uint32_t)(super != 0)) return;
  keep(LOOKS_SUPER, super != 0);
  paint(kept(BALL_AT), SUPER_SONIC_PLAIN + PLAIN_BALL, kept(BALL_SIZE), super, BALL_PLACES);
  paint(kept(EFFECTS_AT), SUPER_SONIC_PLAIN + PLAIN_EFFECTS, kept(EFFECTS_SIZE), super, EFFECTS_PLACES);
}
// ---- Between the two: as his last ring goes, his gold turns to light and then to Sonic's blue, in his own textures. They are
// kept as they were, and put back once the modern Sonic's model has taken his place.
enum { GOLD_KEPT = SUPER_SONIC_KEPT + 52, GOLD_LIST = GOLD_KEPT + 4, GOLD = SUPER_SONIC_PLAIN + 0x1a0000, GOLD_ROOM = 0x100000 };
static float leaving;  // 0 as Super Sonic, and 1 when nothing of him is left.
static void cool(int *r, int *g, int *b) {
  if (*r <= *b) return;
  // How golden it is: neither his skin nor the red of his shoes.
  float gold = ((float)*g / (float)*r - 0.6f) * 6, pale = (0.6f - (float)*b / (float)*r) * 6;
  gold = gold < 0 ? 0 : gold > 1 ? 1 : gold, gold *= pale < 0 ? 0 : pale > 1 ? 1 : pale;
  const float much = gold * leaving * leaving * (3 - 2 * leaving), light = gold * 0.6f * sinf(3.1416f * leaving), v = (float)*r;
  const float to[3] = {v * 0.10f, v * 0.34f, v * 0.95f};
  int *is[3] = {r, g, b};
  for (int i = 0; i < 3; i++) {
    float c = (float)*is[i] + (to[i] - (float)*is[i]) * much;
    c += (255 - c) * light;
    *is[i] = (int)c;
  }
}
static uint32_t cool_565(uint32_t point) {
  int r = (int)(point >> 11) * 255 / 31, g = (int)(point >> 5 & 63) * 255 / 63, b = (int)(point & 31) * 255 / 31;
  cool(&r, &g, &b);
  return (uint32_t)(r * 31 / 255) << 11 | (uint32_t)(g * 63 / 255) << 5 | (uint32_t)(b * 31 / 255);
}
static uint32_t cool_5a3(uint32_t point) {
  const int full = (point & 0x8000) != 0, most = full ? 31 : 15, bits = full ? 5 : 4;
  int r = (int)(point >> 2 * bits & most) * 255 / most, g = (int)(point >> bits & most) * 255 / most, b = (int)(point & most) * 255 / most;
  cool(&r, &g, &b);
  return (point & (full ? 0x8000u : 0x7000u)) | (uint32_t)(r * most / 255) << 2 * bits | (uint32_t)(g * most / 255) << bits | (uint32_t)(b * most / 255);
}
// Texture `i` of the list at `list`: where its points are and how many bytes they take. 0 for one that isn't as his are.
static uint32_t points_at(uint32_t list, uint32_t i, uint32_t *bytes, uint32_t *kind) {
  const uint32_t held = list + i * HELD_WORDS * 4, size = word_at(held + 12), at = word_at(held + 28) << 5 | 0x80000000u;
  *kind = word_at(held + 8), *bytes = (size >> 16) * (size & 0xffff) / (*kind == CMPR ? 2 : 1) * (*kind == CMPR ? 1 : 2);
  return (*kind == CMPR || *kind == RGB5A3 || *kind == RGB565) && *bytes && *bytes <= GOLD_ROOM && host(at) && host(at + *bytes - 1) ? at : 0;
}
static void cool_textures(uint32_t list) {
  const int kept_already = word_at(GOLD_KEPT) == KNOWN_MARK;
  uint32_t to = GOLD;
  if (kept_already && word_at(GOLD_LIST) != list) return;
  for (uint32_t i = 0; i < kept(SUPER_COUNT) && i < MOST_TEXTURES; i++) {
    uint32_t bytes, kind;
    const uint32_t at = points_at(list, i, &bytes, &kind);
    if (!at || to + bytes > GOLD + GOLD_ROOM) continue;
    uint8_t *out = host(at), *was = host(to);
    if (!was) return;
    if (!kept_already) memcpy(was, out, bytes);
    to += up32(bytes);
    if (kind == CMPR) for (uint32_t k = 0; k + 8 <= bytes; k += 8) memcpy(out + k, was + k, 8), colored_square(out + k, cool_565);
    else for (uint32_t k = 0; k + 2 <= bytes; k += 2) {
      const uint32_t point = kind == RGB565 ? cool_565(big16(was + k)) : cool_5a3(big16(was + k));
      out[k] = (uint8_t)(point >> 8), out[k + 1] = (uint8_t)point;
    }
  }
  set_word(GOLD_LIST, list), set_word(GOLD_KEPT, KNOWN_MARK);
}
static void gold_again(void) {
  if (word_at(GOLD_KEPT) != KNOWN_MARK) return;
  set_word(GOLD_KEPT, 0);
  uint32_t from = GOLD;
  for (uint32_t i = 0; i < kept(SUPER_COUNT) && i < MOST_TEXTURES; i++) {
    uint32_t bytes, kind;
    const uint32_t at = points_at(word_at(GOLD_LIST), i, &bytes, &kind);
    if (!at || from + bytes > GOLD + GOLD_ROOM) continue;
    memcpy(host(at), host(from), bytes), from += up32(bytes);
  }
}
// The light around him goes with his gold.
static int shown;  // Whether the Sonic being played is him right now.
static void outline(uint32_t list) {
  uint32_t at[GX_OUTLINED], bytes, kind;
  int count = 0;
  for (uint32_t i = 0; i < kept(SUPER_COUNT) && i < MOST_TEXTURES; i++) if ((at[count] = points_at(list, i, &bytes, &kind))) count++;
  gx_outline_pictures(at, count, shown ? 1 - leaving : 0);
}
// For the title, once a frame: how much of him is gone.
void super_sonic_leaves(float part) {
  leaving = part;
  if (part <= 0 || part >= 1) gold_again();
}

// A model about to be posed: when it is Sonic's it points to the looks he has now. Returns whether it is Super Sonic's.
static int point(uint32_t model) {
  if (!super_sonic_in()) return 0;
  const uint32_t object = word_at(model + MODEL_NODES), super = kept(LOOKS_SUPER), held = word_at(model + MODEL_HELD);
  const int is = object == kept(SUPER_OBJECT);
  if (!is && object != kept(PLAIN_OBJECT)) return 0;
  if (is == (int)super) return is;
  const int from = is ? SUPER_OBJECT : PLAIN_OBJECT, to = super ? SUPER_OBJECT : PLAIN_OBJECT;
  if (!held || word_at(held) != kept(from + 3) || word_at(held + 4) != (is ? held + 8 : kept(PLAIN_POINTS))) return is;
  set_word(model + MODEL_NODES, kept(to)), set_word(model + MODEL_LIST, kept(to + 1)), set_word(model + MODEL_NAMES, kept(to + 2));
  set_word(model + MODEL_COUNT, kept(to + 3)), set_word(held, kept(to + 3)), set_word(held + 4, super ? held + 8 : kept(PLAIN_POINTS));
  return (int)super;
}

static int change(uint8_t *sonic, uint8_t *super, uint32_t at) {
  uint32_t model_size, had, room, ball_size = 0;
  uint8_t *models = file_of(sonic, "sonic_model.one", 0), *model = file_of(models, "sonic_model_default.one", 0);
  uint8_t *entry = model ? entry_of(model, "sonic.gno") : 0, *old = model ? file_of(model, "sonic.gno", &had) : 0;
  const uint8_t *his = file_of(file_of(file_of(super, "ssonic_model.one", 0), "ssonic_model_default.one", 0), "s_sonic.gno", &model_size);
  uint8_t *textures = file_of(file_of(sonic, "sonic_texture.one", 0), "sonic_texture_default.one", &room);
  uint8_t *his_textures = file_of(file_of(super, "ssonic_texture.one", 0), "ssonic_texture_default.one", 0);
  uint8_t *ball = file_of(file_of(sonic, "sonic_texture.one", 0), "sonic_texture_spin.one", &ball_size);
  if (his) learn_quills(super);
  if (!old || !his || !textures || !his_textures || model_size > had) return 0;
  if (!ball || !keep_plain(his, model_size, at + (uint32_t)(old - sonic), old, had, textures, room, at + (uint32_t)(ball - sonic), ball, ball_size)) fprintf(stderr, "super sonic: the modern Sonic's looks can't be kept, so his stay without rings\n");
  if (!dress(textures, room, his_textures)) { keep(KNOWN, 0); return 0; }
  if (ball) gild_all(ball, ball_size);
  memcpy(old, his, model_size), memset(old + model_size, 0, had - model_size);
  put_little(entry + NAME + 4, model_size);
  return 1;
}

// His effects, the aura and the others of ef_chr_ssonic.nep. The game numbers its effects by a file's place in the folder of a
// stage's effects, and in every stage but his fight's his place, the fifth, has an empty file. That one is made to be his: a
// copy in the part of the console's memory that is its system's, which no game uses and this console leaves empty. It is a
// fresh copy each time, as the game changes it when it takes it in.
static const char EFFECTS_FROM[] = "one_wii/load_main_game/stage175/common_dump.onz";
static void bring_effects(uint32_t at, uint8_t *folder) {
  static uint8_t *his;
  static uint32_t size;
  uint8_t *entry = folder + FIRST + EFFECTS_PLACE * ENTRY, *sonics;
  uint32_t sonics_size = 0;
  if (memcmp(folder, "one.", 4) || disc_little(folder + 4) <= EFFECTS_PLACE || !(sonics = file_of(folder, "ef_chr_sonic.nep", &sonics_size))) return;
  // In his own fight the game has his effects there, and all of it is left to the game.
  keep(EFFECTS_AT, 0);
  forget_places();
  if (strncmp((const char *)entry, "space.bin", NAME)) { keep(KNOWN, 0); return; }
  uint8_t *plain = host(SUPER_SONIC_PLAIN + PLAIN_EFFECTS);
  if (plain && sonics_size <= PLAIN_EFFECTS_ROOM) memcpy(plain, sonics, sonics_size), keep(EFFECTS_AT, at + (uint32_t)(sonics - folder)), keep(EFFECTS_SIZE, sonics_size);
  gild_all(sonics, sonics_size);
  if (!his) {
    uint32_t bytes, had = 0;
    uint8_t *stage = disc_unpacked(EFFECTS_FROM, &bytes), *effects = stage ? file_of(file_of(stage, "particle_stage175.one", 0), "ef_chr_ssonic.nep", &had) : 0;
    if (effects && had <= EFFECTS_ROOM && (his = malloc(had))) memcpy(his, effects, size = had);
    free(stage);
  }
  uint8_t *to = host(SUPER_SONIC_EFFECTS);
  if (his && to) {
    memcpy(to, his, size);
    memset(entry, 0, NAME), strcpy((char *)entry, "ef_chr_ssonic.nep");
    put_little(entry + NAME, SUPER_SONIC_EFFECTS - at), put_little(entry + NAME + 4, size);  // From the folder's start, going round if need be.
  }
  fprintf(stderr, "super sonic: his effects %s\n", his && to ? "are in" : "can't be read");
}

int super_sonic_on(void) { return video_settings_super(); }

// ---- How fast he goes: as the Xbox 360's Sonic with all his levels, by its own numbers. He goes faster the more rings he
// has, in steps of 25, and in the parts seen from the side it has other numbers. Both games measure in the same units.
// Against a boss he keeps the modern Sonic's, which those fights were set right with.
static int against_boss(void) { return stage_number() % 10 == 5 || stage_number() == 174; }
int super_sonic_fights(void) { return against_boss(); }
enum { USUAL_SPEED = SUPER_SONIC_KEPT + 36 };  // The modern Sonic's out of his boost, the last time it was asked for, where a saved state keeps it.
float super_sonic_speed(float usual, int rings, int boosts) {
  enum { STEP = 25, STEPS = 4, FASTEST = 145, SIDE = 40 };
  const float plain = boosts ? usual / 1.5f : usual;
  uint32_t bits;
  memcpy(&bits, &plain, 4);
  set_word(USUAL_SPEED, bits);
  if (against_boss()) return usual;
  const int side = plain < SIDE, first = rings / STEP, second = (rings - 100) / STEP, third = (rings - 200) / STEP;
  float speed = side ? 30 : 60;
  speed += (side ? 1.5f : 2.5f) * (float)(first > STEPS ? STEPS : first);
  if (rings > 100) speed += (side ? 0.8f : 1.0f) * (float)(second > STEPS ? STEPS : second);
  if (rings > 200) speed += 0.5f * (float)third;
  if (boosts) speed *= side ? 1.6f : 1.5f;
  if (speed > FASTEST) speed = FASTEST;
  return speed > usual ? speed : usual;
}

static const char *his_path(void) {
  static char path[96];
  snprintf(path, sizeof path, "%s/character/supersonic/ssonic_always.onz", disc_folder(options_menu_language()));
  return path;
}
static uint8_t *his_folder(void) {
  uint32_t bytes;
  return disc_unpacked(his_path(), &bytes);
}
void super_sonic_prepares(void) { if (super_sonic_on()) disc_prepare(his_path()), disc_prepare(EFFECTS_FROM); }

// How fast they wave: once a second when he stands, and three times in his boost, as in his own movements.
static float wind, boosting, going;
float super_sonic_boosts(void) { return boosting; }
void super_sonic_moves(float speed, int boosts) {
  going = speed;
  wind = speed > 40 ? 1 : speed > 0 ? speed / 40 : 0;
  boosting += ((float)(boosts != 0) - boosting) * 0.2f;
}

void super_sonic_seen(int is) {
  shown = is;
  if (!is) gx_outline_pictures(0, 0, 0);
}
int super_sonic_shown(void) { return shown; }

// A state saved by an earlier version of the port has him in, with nothing kept to change him back: it is read again.
static void adopt(uint32_t model, uint32_t object) {
  uint32_t bytes = 0, size = 0, plain_size = 0, room = 0, points[4];
  uint8_t *super = his_folder(), *all = disc_unpacked("one_wii/load_main_game/common/cmn_sv_sonic.onz", &bytes), *sonic = all ? file_of(all, "sonic_always.one", 0) : 0;
  const uint8_t *his = super ? file_of(file_of(file_of(super, "ssonic_model.one", 0), "ssonic_model_default.one", 0), "s_sonic.gno", &size) : 0;
  const uint8_t *plain = sonic ? file_of(file_of(file_of(sonic, "sonic_model.one", 0), "sonic_model_default.one", 0), "sonic.gno", &plain_size) : 0;
  uint8_t *textures = sonic ? file_of(file_of(sonic, "sonic_texture.one", 0), "sonic_texture_default.one", &room) : 0;
  if (his) learn_quills(super);
  keep(EFFECTS_AT, 0);
  if (his && plain && textures && points_of(his, size, 0, points) && word_at(model + MODEL_LIST) == object - points[0] + points[1])
    keep_plain(his, size, object - points[0], plain, plain_size, textures, room, 0, plain, 0);
  free(super), free(all);
}
// His movements are the modern Sonic's, and the game plays those of running faster the faster he goes: beyond the fastest the
// modern Sonic runs, his steps stay at that one's pace.
static int waits;  // He is held still, and so is the movement he was in.
void super_sonic_waits(int does) { waits = does; }
float super_sonic_steps(uint32_t model, float rate) {
  if (waits && model && super_sonic_in() && (word_at(model + MODEL_NODES) == kept(SUPER_OBJECT) || word_at(model + MODEL_NODES) == kept(PLAIN_OBJECT))) return 0;
  const uint32_t bits = word_at(USUAL_SPEED);
  float usual;
  memcpy(&usual, &bits, 4);
  usual *= 1 + 0.5f * boosting;
  if (rate <= 1 || !(usual > 1) || going <= usual || !model || !point(model)) return rate;
  rate *= usual / going;
  return rate > 1 ? rate : 1;
}
// Whether what he does lets him change into Super Sonic: he is on his feet, still or running, or in the air by a jump, a fall or a
// spring, and not doing anything else.
static uint32_t plays;  // The game's number for his movement.
int super_sonic_stands(void) {
  static const struct { uint32_t first, last; } may[] = {{0, 6}, {8, 11}, {14, 26}, {34, 36}, {42, 42}, {53, 53}, {83, 99}, {115, 115}, {127, 128}, {176, 187}, {218, 218}};
  for (unsigned i = 0; i < sizeof may / sizeof *may; i++) if (plays >= may[i].first && plays <= may[i].last) return 1;
  return 0;
}
void super_sonic_pose(uint32_t model, float seconds) {
  enum { MODELS = 4 };
  static struct { uint32_t model; float phase; SuperFlight flight; SuperVictory victory; } seen[MODELS];
  static uint32_t looked;
  static int next, learned;
  if (!model) return;
  const uint32_t object = word_at(model + MODEL_NODES);
  if (shown && !super_sonic_in() && object && object != looked) {
    // The model that has as many bones, and as many textures, as his.
    if (word_at(object + 40) == BONES && word_at(model + MODEL_COUNT) == 4) looked = object, adopt(model, object);
  }
  const int super = point(model);
  modern_face_pose(model, seconds);
  if (super_sonic_in() && (word_at(model + MODEL_NODES) == kept(SUPER_OBJECT) || word_at(model + MODEL_NODES) == kept(PLAIN_OBJECT))) {
    plays = word_at(model + MODEL_MOVEMENT);
    super_change_pose(model);
  }
  if (!super) return;
  int i = 0;
  while (i < MODELS && seen[i].model != model) i++;
  if (i == MODELS) i = next, next = (next + 1) % MODELS, seen[i].model = model, seen[i].phase = 0, seen[i].flight = (SuperFlight){0}, seen[i].victory = (SuperVictory){0};
  super_flight_pose(&seen[i].flight, model, seconds, shown, boosting);
  super_flight_stands(&seen[i].flight, model, seconds, shown && !waits && !(leaving > 0), seen[i].phase);
  super_idle_pose(model, seconds, shown && !waits && !(leaving > 0));
  super_victory_pose(&seen[i].victory, model, seconds, shown);
  if (shown) super_wall_pose(model);
  if (!waves && !learned) {  // A saved state brought him in, and his folder wasn't opened.
    learned = 1;
    uint8_t *super = his_folder();
    if (super) learn_quills(super);
    free(super);
  }
  outline(word_at(model + MODEL_HELD) + 8);
  if (leaving > 0 && leaving < 1 && super_sonic_in()) cool_textures(word_at(model + MODEL_HELD) + 8);
  if (!waves) return;
  const uint32_t pose = word_at(model + MODEL_POSE);
  uint8_t *turns = pose ? host(pose + FIRST_QUILL * POSE_BYTES + POSE_TURN) : 0;
  if (!turns) return;
  seen[i].phase += seconds * (1 + wind + (2 - wind) * boosting);
  seen[i].phase -= floorf(seen[i].phase);
  const float at = seen[i].phase * WAVE_STEPS;
  const int step = at >= WAVE_STEPS ? WAVE_STEPS - 1 : (int)at;
  for (int quill = 0; quill < QUILLS; quill++) {
    float idle[4], boost[4], turn[4];
    turn_between(idle_wave[step][quill], idle_wave[step + 1][quill], at - (float)step, idle);
    turn_between(boost_wave[step][quill], boost_wave[step + 1][quill], at - (float)step, boost);
    turn_between(idle, boost, boosting, turn);
    if (leaving > 0) {  // They go down to where Sonic's movement has them.
      float his[4], down = leaving * leaving * (3 - 2 * leaving);
      for (int part = 0; part < 4; part++) {
        const uint32_t bits = big32(turns + quill * POSE_BYTES + part * 4);
        memcpy(&his[part], &bits, 4), idle[part] = turn[part];
      }
      turn_between(idle, his, down, turn);
    }
    for (int part = 0; part < 4; part++) {
      union { float value; uint32_t bits; } word = {turn[part]};
      uint8_t *to = turns + quill * POSE_BYTES + part * 4;
      to[0] = (uint8_t)(word.bits >> 24), to[1] = (uint8_t)(word.bits >> 16), to[2] = (uint8_t)(word.bits >> 8), to[3] = (uint8_t)word.bits;
    }
  }
}

void super_sonic_opens(uint32_t at) {
  uint8_t *folder = host(at);
  if (!folder) return;
  uint8_t *sonic = file_of(folder, "sonic_always.one", 0);
  if (sonic || file_of(folder, "ssonic_model.one", 0)) keep(KNOWN, 0);  // Another Sonic is coming in, or the game's own Super Sonic.
  if (sonic) save_select_prize();
  if (!video_settings_super() || super_sonic_away()) return;
  if (sonic) set_word(GOLD_KEPT, 0);
  bring_effects(at, folder);
  if (!sonic) return;
  uint8_t *super = his_folder();
  fprintf(stderr, "super sonic: %s\n", !super ? "his folder can't be read" : change(sonic, super, at + (uint32_t)(sonic - folder)) ? "in Sonic's place" : "Sonic's folder isn't as expected, left as it was");
  free(super);
}
