// Music and effects apart, and the voices' language, for the options menu (game_sound.h).
//
// The game mixes everything on the console's one mixer, 96 voices whose blocks are in a row. The
// effects take them from the bottom, and the sound library's streams have the last ones from the
// start, two for each stream's left and right: its streams are in a row too, each with the word
// at 12 for its output, whose voices are at 8 and 12, with their place among the 96 at 24.
// The first two streams play a stage's music (its files have more than one track), the third the
// music of the menus, the towns and the map. The fourth plays single sounds and what's said, so
// it goes with the effects. A cutscene's sound is one stream with its music, effects and words
// together, which only the master volume can change; it's made as the cutscene starts, after them.
//
// The voices are on the disc in English and Japanese, in folders with the same files, and the
// game only names the English one. A file is opened by its place in the disc's table, which the
// console has put in memory, so the Japanese voices are the English files' entries with the
// place and size of the Japanese ones. A cutscene's film only has English in it.
//
// The texts are the other way round: the game names the Japanese file, and has a list of what each
// is in its language, two names of 64 letters for each, made at the title from a list on the disc.
// It is only used in the language it was made for, so with another chosen later the texts would
// come in Japanese. The language's folder has the same files, so the list is made again from it.
#include <stdio.h>
#include <string.h>

#include "cpu.h"
#include "game_sound.h"
#include "guest_memory.h"
#include "options_state.h"
#include "pad_ps2.h"

enum { STREAMS = 0x8081baf8, STREAM_BYTES = 0xc4, STREAM_COUNT = 16, MUSIC_STREAMS = 3, EFFECT_STREAMS = 4 };
enum { BLOCKS = 0x807b83c0, BLOCK_BYTES = 0x140, VOICES = 96 };
enum { EFFECT, MUSIC, FILM };
static uint8_t kind[VOICES];
static int wanted;

static uint32_t word(uint32_t address) { return address >= 0x80004000u && address < 0x817ffff0u && !(address & 3) ? rd32(address) : 0; }

typedef struct { uint32_t entry, english[2], japanese[2]; } Said;
static Said said[1024];
static int said_count = -1;

static const char *entry_name(uint32_t table, uint32_t names, uint32_t entry) { return (const char *)host(names + (rd32(table + entry * 12) & 0xffffff)); }
static int is_folder(uint32_t table, uint32_t entry) { return rd32(table + entry * 12) >> 24; }
static uint32_t after(uint32_t table, uint32_t entry) { return is_folder(table, entry) ? rd32(table + entry * 12 + 8) : entry + 1; }

static uint32_t inside(uint32_t table, uint32_t names, uint32_t folder, const char *name) {
  for (uint32_t i = folder + 1; i < after(table, folder); i = after(table, i)) if (!strcmp(entry_name(table, names, i), name)) return i;
  return 0;
}

static void pair_file(uint32_t table, uint32_t english, uint32_t japanese) {
  if (said_count >= (int)(sizeof said / sizeof said[0])) return;
  uint32_t e = table + english * 12, j = table + japanese * 12;
  said[said_count++] = (Said){english, {rd32(e + 4), rd32(e + 8)}, {rd32(j + 4), rd32(j + 8)}};
}

static void pair_folders(uint32_t table, uint32_t names, uint32_t english, uint32_t japanese) {
  for (uint32_t i = english + 1; i < after(table, english); i = after(table, i)) {
    uint32_t other = inside(table, names, japanese, entry_name(table, names, i));
    if (!other || is_folder(table, other) != is_folder(table, i)) continue;
    if (is_folder(table, i)) pair_folders(table, names, i, other);
    else pair_file(table, i, other);
  }
}

static void find_voices(uint32_t table) {
  uint32_t count = rd32(table + 8), names = table + count * 12, english = 0, japanese = 0;
  said_count = 0;
  for (uint32_t i = 1; i < count && !japanese; i++) {
    if (!is_folder(table, i) || strcmp(entry_name(table, names, i), "VOICE")) continue;
    english = inside(table, names, i, "ENG"), japanese = inside(table, names, i, "JPN");
  }
  if (english && japanese) pair_folders(table, names, english, japanese);
  // A song of a cutscene is there in both too, with the language at the end of its name.
  for (uint32_t i = 1; i + 1 < count; i++) {
    const char *name = entry_name(table, names, i), *end = strstr(name, "_en.adx");
    if (is_folder(table, i) || !end) continue;
    for (uint32_t j = i > 4 ? i - 4 : 1; j < i + 4 && j < count; j++) {
      const char *other = entry_name(table, names, j);
      if (!is_folder(table, j) && !strncmp(name, other, (size_t)(end - name)) && !strcmp(other + (end - name), "_jp.adx")) pair_file(table, i, j);
    }
  }
  fprintf(stderr, "options: %d files of what's said, in English and Japanese\n", said_count);
}

// A saved state brings back the table it was saved with, so its first file is looked at each time.
static void choose_voices(void) {
  uint32_t table = rd32(0x80000038);
  if (!host(table) || (table & 3)) return;
  if (said_count < 0) find_voices(table);
  if (!said_count) return;
  const uint32_t *now = options_state.japanese_voices ? said[0].japanese : said[0].english;
  if (rd32(table + said[0].entry * 12 + 4) == now[0]) return;
  for (int i = 0; i < said_count; i++) {
    const uint32_t *place = options_state.japanese_voices ? said[i].japanese : said[i].english;
    wr32(table + said[i].entry * 12 + 4, place[0]);
    wr32(table + said[i].entry * 12 + 8, place[1]);
  }
  fprintf(stderr, "options: what's said is in %s\n", options_state.japanese_voices ? "Japanese" : "English");
}

enum { LIST_LANGUAGE = 0, LIST_NAMES = 4, LIST_COUNT = 8, LIST_LOADING = 12, NAME_BYTES = 64, LIST_BYTES = 0x1d800 };

static void list_name(uint32_t at, const char *folder, const char *path) {
  char name[NAME_BYTES] = "";
  if (folder) snprintf(name, sizeof name, "%s/%s", folder, path);
  for (uint32_t i = 0; i < NAME_BYTES; i++) wr8(at + i, (uint8_t)name[i]);
}

static uint32_t list_texts(uint32_t table, uint32_t names, uint32_t folder, const char *language, const char *path, uint32_t list, uint32_t count) {
  for (uint32_t i = folder + 1; i < after(table, folder); i = after(table, i)) {
    char inner[NAME_BYTES * 2];
    snprintf(inner, sizeof inner, "%s%s%s", path, *path ? "/" : "", entry_name(table, names, i));
    if (is_folder(table, i)) { count = list_texts(table, names, i, language, inner, list, count); continue; }
    char *end = strstr(inner, ".onz");  // The game asks for .one, and finds the packed file itself.
    if (!end || (count + 1) * NAME_BYTES * 2 > LIST_BYTES) continue;
    strcpy(end, ".one");
    if (strlen(language) + 1 + strlen(inner) >= NAME_BYTES) continue;
    list_name(list + count * NAME_BYTES * 2, "one_wii", inner);
    list_name(list + count * NAME_BYTES * 2 + NAME_BYTES, language, inner);
    count++;
  }
  return count;
}

void game_texts_language(uint32_t at, int language) {
  static const char *const folders[] = {0, "one_wii_lUS", 0, "one_wii_lFRA", "one_wii_lGER", "one_wii_lITA", "one_wii_lSPA"};
  uint32_t table = rd32(0x80000038), list = rd32(at + LIST_NAMES);
  if ((int)rd32(at + LIST_LANGUAGE) == language || rd32(at + LIST_LOADING) || !host(table) || (table & 3) || !list || !host(list)) return;
  const char *folder = language >= 0 && language < (int)(sizeof folders / sizeof folders[0]) ? folders[language] : 0;
  uint32_t entries = rd32(table + 8), names = table + entries * 12, count = 0;
  if (folder) {
    uint32_t found = inside(table, names, 0, folder);
    if (!found) return;
    list_name(list, 0, 0), list_name(list + NAME_BYTES, 0, 0);  // The game's own starts with an empty one.
    count = list_texts(table, names, found, folder, "", list, 1);
  }
  wr32(at + LIST_COUNT, count), wr32(at + LIST_LANGUAGE, (uint32_t)language);
  fprintf(stderr, "options: %u files of texts, from %s\n", count, folder ? folder : "one_wii");
}

void game_sound_look(void) {
  wanted = pad_ps2_game();
  if (!wanted) return;
  choose_voices();
  if (options_state.music == 10 && options_state.effects == 10) return;
  memset(kind, EFFECT, sizeof kind);
  for (int i = 0; i < STREAM_COUNT; i++) {
    uint32_t stream = STREAMS + (uint32_t)i * STREAM_BYTES, out = word(stream + 12);
    if (!(word(stream) >> 24) || !out) continue;
    for (int side = 0; side < 2; side++) {
      uint32_t voice = word(out + 8 + (uint32_t)side * 4), place = voice ? word(voice + 24) : VOICES;
      if (place < VOICES) kind[place] = i < MUSIC_STREAMS ? MUSIC : i < EFFECT_STREAMS ? EFFECT : FILM;
    }
  }
}

// A step of the options is a tenth, and each is heard as about as much quieter: the square does that.
static int loudness(int tenths) { return tenths * tenths * 256 / 100; }

int game_sound_gain(uint32_t address) {
  uint32_t place = (address - BLOCKS) / BLOCK_BYTES;
  if (!wanted || address < BLOCKS || place >= VOICES || (options_state.music == 10 && options_state.effects == 10) || kind[place] == FILM) return 256;
  return loudness(kind[place] == MUSIC ? options_state.music : options_state.effects);
}

// The game plays at most four of one sound at a time and leaves out the next. A menu's lasts two
// seconds, so tabs changed quickly were heard four times and then not at all. The ones before are
// told to end, as the game does with one it stops, and leave the count with it.
enum { SOUNDS = 48, SOUND_FIRST = 40, SOUND_BYTES = 60, SOUND_FLAGS = 8, SOUND_NUMBER = 16, SOUND_ON = 1, SOUND_ENDS = 0x20 };
void game_sound_again(uint32_t sounds, uint32_t number) {
  if (!sounds || !host(sounds)) return;
  for (uint32_t i = 0; i < SOUNDS; i++) {
    uint32_t at = sounds + SOUND_FIRST + i * SOUND_BYTES, flags = rd16(at + SOUND_FLAGS);
    if ((flags & SOUND_ON) && rd32(at + SOUND_NUMBER) == number) wr16(at + SOUND_FLAGS, (uint16_t)(flags | SOUND_ENDS)), wr32(at + SOUND_NUMBER, 0);
  }
}

int game_sound_headphones(void) { return options_state.headphones; }

// Asked by the game's code as a common fight of the Werehog's begins (experiment_battle_music.py).
int battle_music_off(void) { return options_state.werehog && !options_state.battle_music; }

int game_sound_effects(void) { return loudness(options_state.effects); }
