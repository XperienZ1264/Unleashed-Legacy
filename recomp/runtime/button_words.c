// The Werehog's mission cards and learnt moves, with the player's buttons (button_words.h).
//
// The card that opens six of his missions ("x Button: right punch") and the results screen, when
// he learns a move, have the Classic Controller's buttons written as plain letters, whatever
// controller is used. Their texts are numbers of letters on a sheet. Where a text names a button,
// its letter becomes one that no text shown uses, and pad_icons.c paints the button on that
// one, as it does with the signs in Chip's advice.
//
// The cards of the fight as the Gaia Colossus name them too, and the stick, but their sheets have
// no letters to spare. The title has letters of its own, a point larger than the same ones below
// it: it is written with those instead, and its own become the buttons.
#include <stdio.h>
#include <string.h>

#include "cpu.h"
#include "guest_memory.h"
#include "button_words.h"
#include "pad_ps2.h"

// Each text by a hash of its letters, how many they are, the second and the third, to find it
// quickly, and where it names a button: the letter it has there and the one it gets.
enum { MOST_NAMED = 3, MOST_LETTERS = 128 };
static const struct { uint64_t hash; int count; uint32_t second, third; struct { int at; uint32_t was, now; } named[MOST_NAMED]; } texts[] = {
  // Missions, JPN
  {0x6f22454ba29214b8ull, 29, 20, 20, {{0, 19, 127}, {15, 31, 124}}},
  {0x18ca65b9e0307e68ull, 37, 20, 20, {{0, 19, 127}, {9, 31, 124}}},
  {0x25548fabfe4df862ull, 31, 21, 10, {{0, 63, 129}, {18, 19, 127}, {24, 31, 124}}},
  {0xc469b65eda77f22full, 30, 96, 73, {{8, 19, 127}, {20, 31, 124}}},
  {0x2e689390b79e411bull, 20, 22, 21, {{11, 107, 128}}},
  {0x441e2d2c1d20c481ull, 20, 22, 21, {{11, 107, 128}}},
  {0xea6f126211505eccull, 37, 20, 20, {{0, 19, 127}, {9, 31, 124}}},
  // Missions, US
  {0x9f68256bef05882full, 49, 14, 14, {{0, 13, 60}, {25, 27, 55}}},
  {0x05a4123d36e693aeull, 111, 33, 26, {{45, 13, 60}, {66, 27, 55}}},
  {0x0d0299925e1f1ecfull, 74, 21, 33, {{17, 32, 57}, {48, 13, 60}, {64, 27, 55}}},
  {0xcbe3ca85d1b75d5dull, 54, 21, 29, {{12, 13, 60}, {27, 27, 55}}},
  {0xe406261de1fcd4a5ull, 59, 21, 29, {{12, 33, 56}}},
  {0x0a3a17db8b14a1d5ull, 59, 21, 29, {{12, 33, 56}}},
  {0x2da6767ac992711cull, 84, 28, 17, {{16, 13, 60}, {32, 27, 55}}},
  // Missions, FRA
  {0x8904066b68df097bull, 54, 14, 15, {{8, 19, 57}, {35, 26, 58}}},
  {0x649c51b561132fcfull, 90, 32, 16, {{28, 19, 57}, {46, 26, 58}}},
  {0x1f610bd1f14094ebull, 81, 16, 16, {{27, 11, 60}, {61, 19, 57}, {79, 26, 58}}},
  {0xca2d62b714117f6cull, 64, 34, 34, {{25, 19, 57}, {43, 26, 58}}},
  {0xe8d9c2bf3dd8ffd6ull, 60, 34, 34, {{25, 27, 59}}},
  {0x1c6ea2e718e8c9b5ull, 60, 34, 34, {{25, 27, 59}}},
  {0xfbb12bc5c09853ceull, 99, 32, 16, {{28, 19, 57}, {46, 26, 58}}},
  // Missions, GER
  {0x09588e23b12214acull, 44, 14, 15, {{0, 13, 62}, {23, 30, 63}}},
  {0xdc3042e37406ecb0ull, 100, 35, 36, {{25, 13, 62}, {44, 30, 63}}},
  {0xaacf0fe5e873b859ull, 77, 35, 22, {{18, 12, 66}, {49, 13, 62}, {69, 30, 63}}},
  {0x6581122e1cd5134cull, 52, 35, 36, {{24, 13, 62}, {44, 30, 63}}},
  {0xd4bc7280b7c18bc7ull, 61, 35, 36, {{13, 28, 64}}},
  {0xe327cfbb509b478cull, 61, 35, 36, {{13, 28, 64}}},
  {0x4366342cbc470612ull, 109, 35, 36, {{25, 13, 62}, {44, 30, 63}}},
  // Missions, ITA
  {0x53e21e46a10cc9cbull, 57, 14, 15, {{26, 28, 60}, {56, 30, 55}}},
  {0x0bed584a9dc12b24ull, 82, 23, 20, {{21, 28, 60}, {40, 30, 55}}},
  {0x20d4886c9f38910bull, 78, 37, 37, {{28, 40, 57}, {57, 28, 60}, {76, 30, 55}}},
  {0x7835b3654821f360ull, 63, 23, 20, {{21, 28, 60}, {40, 30, 55}}},
  {0x9469dd2497c7f509ull, 59, 23, 20, {{21, 27, 56}}},
  {0xb5a9a1e15802ada2ull, 59, 23, 20, {{21, 27, 56}}},
  {0x657f1c1991ffa6e8ull, 82, 23, 20, {{21, 28, 60}, {40, 30, 55}}},
  // Missions, SPA
  {0x5492ce2d74fb93afull, 59, 14, 15, {{7, 19, 56}, {36, 31, 57}}},
  {0x328077f1442ef1bbull, 92, 22, 34, {{18, 19, 56}, {35, 31, 57}}},
  {0x628893c26ac8af32ull, 72, 40, 25, {{24, 43, 59}, {53, 19, 56}, {70, 31, 57}}},
  {0xf0a1c525b5e38c2aull, 65, 22, 34, {{18, 19, 56}, {35, 31, 57}}},
  {0xe248629e7c59dac8ull, 55, 22, 34, {{18, 25, 58}}},
  {0x076b5fba56027f9aull, 56, 22, 34, {{18, 25, 58}}},
  {0xc11dc5d91602db9cull, 92, 22, 34, {{18, 19, 56}, {35, 31, 57}}},
  // Results, JPN
  {0x069cb9fe0d403b13ull, 14, 186, 186, {{0, 185, 182}}},
  {0xdf7faf6619a6bc13ull, 48, 186, 194, {{15, 199, 184}, {32, 202, 183}}},
  {0x502a5a9ff5b5a8a5ull, 34, 186, 189, {{20, 185, 182}}},
  {0xf390cc600cc0b2ddull, 58, 186, 187, {{0, 210, 210}, {34, 199, 184}, {45, 202, 183}}},
  {0xe264daa19952e21dull, 34, 186, 189, {{19, 185, 182}}},
  // Results, US
  {0x97140e7bd4c2827bull, 29, 62, 63, {{16, 69, 58}}},
  {0x0d42f54c5ed3a07full, 73, 62, 63, {{16, 74, 60}, {34, 75, 59}}},
  {0x47a796fee42ab4cfull, 75, 62, 63, {{16, 69, 58}}},
  {0x0b21ce690325a949ull, 95, 62, 63, {{23, 88, 88}, {63, 74, 60}, {81, 75, 59}}},
  {0x71fbe86fcd37f19cull, 74, 62, 63, {{16, 69, 58}}},
  // Results, FRA
  {0xe256a849bdc7cc61ull, 36, 66, 67, {{35, 79, 62}}},
  {0x4155dd7bd9c7dedbull, 87, 66, 67, {{34, 80, 63}, {56, 81, 64}}},
  {0xff9c4c9fb9915accull, 80, 66, 67, {{34, 79, 62}}},
  {0x8291ad3baa6e24d3ull, 107, 66, 77, {{38, 91, 91}, {83, 80, 63}, {105, 81, 64}}},
  {0x1486ade283a4ade9ull, 81, 66, 67, {{34, 79, 62}}},
  // Results, GER
  {0x9d257124e6887094ull, 31, 66, 67, {{18, 75, 63}}},
  {0x37700e289eb853e9ull, 70, 66, 67, {{34, 85, 62}, {56, 86, 64}}},
  {0x0cdc996ad229241full, 89, 66, 67, {{18, 75, 63}}},
  {0xcd2fa95626365e20ull, 109, 66, 67, {{24, 94, 94}, {73, 85, 62}, {95, 86, 64}}},
  {0x7770c6fa5c32a4fcull, 88, 66, 67, {{18, 75, 63}}},
  // Results, ITA
  {0x85dc9df1ba44d41dull, 32, 65, 66, {{30, 75, 79}}},
  {0xba776d7c6a6732caull, 86, 65, 66, {{30, 79, 63}, {54, 81, 62}}},
  {0x5ef1789e9ea1a28dull, 77, 65, 66, {{30, 75, 79}}},
  {0xbeeae7620a149b74ull, 105, 65, 88, {{40, 89, 89}, {79, 79, 63}, {103, 81, 62}}},
  {0x6b94afd27fbf3764ull, 78, 65, 66, {{30, 75, 79}}},
  // Results, SPA
  {0xf1e55947131249dcull, 25, 66, 67, {{24, 70, 62}}},
  {0x06c194735fb4066aull, 91, 66, 67, {{24, 78, 64}, {42, 79, 63}}},
  {0xac3b89c8d8f352e0ull, 69, 66, 67, {{24, 70, 62}}},
  {0xc513e680852bd5a2ull, 93, 66, 89, {{32, 93, 93}, {73, 78, 64}, {91, 79, 63}}},
  {0xc3af2c0cd5937762ull, 73, 66, 67, {{25, 70, 62}}},
};
enum { TEXTS = sizeof texts / sizeof *texts };

// The Colossus' four texts in each language: their hashes, how many letters, the second and third.
// `own` are the title's letters taken for x, y, a and the stick, in three pieces, `same` what is
// written instead. Where the pages name x, y and a, and the stick: how many letters its words
// have at the start of a line, and a letter with nothing in it.
enum { TITLE, MOVES, PUNCHES, BOTH, PAGES, TAKEN = 6 };
static const struct {
  struct { uint64_t hash; uint32_t count, second, third; } page[PAGES];
  uint8_t own[TAKEN], same[TAKEN], x_at, y_at, a_at, stick_letters, blank;
} colossus[] = {
  {{{0xc5473826c0d6a67dull, 8, 31, 32}, {0x5c9970ab658eae7aull, 51, 54, 55}, {0xb8ba0cc9e9952347ull, 25, 73, 74}, {0x7cc959f2c8fa958cull, 17, 39, 40}},
   {72, 79, 38, 54, 55, 56}, {72, 79, 38, 54, 55, 56}, 0, 13, 0, 6, 10},  // JPN, whose x, y, a and stick are nowhere else.
  {{{0xc4a34688f061521aull, 32, 11, 12}, {0xd48ce296cf062132ull, 88, 26, 26}, {0x78ca01b053f8e5a8ull, 48, 26, 26}, {0x8308ac0ed2d8a7b9ull, 52, 39, 33}},
   {17, 20, 19, 11, 12, 22}, {38, 33, 40, 37, 42, 44}, 0, 25, 12, 8, 26},  // US
  {{{0xfe32c1eb17090e80ull, 25, 11, 12}, {0xcd4df5e6c52b5761ull, 155, 25, 26}, {0x309252378b5b1e5dull, 54, 44, 38}, {0x7386a8cc22e15293ull, 67, 54, 54}},
   {17, 23, 20, 11, 12, 22}, {32, 38, 36, 44, 49, 34}, 8, 35, 25, 8, 29},  // FRA
  {{{0xbdcf99a529ce9c32ull, 28, 11, 12}, {0x2d5c418f45890ea4ull, 110, 25, 26}, {0xa51f82c481d69e2full, 44, 25, 45}, {0x4457ead4f56a6949ull, 60, 41, 42}},
   {17, 23, 20, 11, 12, 22}, {40, 38, 33, 46, 32, 37}, 0, 23, 13, 7, 35},  // GER
  {{{0xbe7ca43956776642ull, 31, 11, 12}, {0xf5812b13efafd838ull, 105, 24, 25}, {0x70bfdec90d3fba26ull, 57, 42, 39}, {0x721340395112efe5ull, 63, 31, 38}},
   {17, 22, 16, 11, 12, 21}, {38, 42, 34, 32, 30, 29}, 26, 56, 21, 15, 28},  // ITA
  {{{0xdb911959255ee82full, 31, 11, 12}, {0xc9b1fa4e237d816eull, 174, 24, 25}, {0x7062a6925e23fe5eull, 59, 38, 44}, {0xce73bd5fe414bc3full, 52, 32, 25}},
   {17, 22, 16, 11, 12, 21}, {35, 32, 24, 38, 26, 40}, 7, 36, 18, 18, 28},  // SPA
};
enum { LANGUAGES = sizeof colossus / sizeof *colossus, LONGEST_PAGE = 174 };

static uint32_t letter(const uint8_t *at) { return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3]; }

// Changes the text at this place, if it is one of them. A text changed before is known too.
static int change(uint8_t *at, const uint8_t *end) {
  int changed = 0;
  uint32_t second = letter(at + 4), third = letter(at + 8);
  for (int t = 0; t < TEXTS; t++) {
    if (texts[t].second != second || texts[t].third != third || at + texts[t].count * 4 > end) continue;
    int alike = 1, whole = 1;
    for (int n = 0; n < MOST_NAMED && texts[t].named[n].was; n++) {
      uint32_t here = letter(at + texts[t].named[n].at * 4);
      alike &= here == texts[t].named[n].was || here == texts[t].named[n].now;
      whole &= here == texts[t].named[n].now;
    }
    if (!alike || whole) continue;
    uint64_t hash = 14695981039346656037ull;
    for (int i = 0; i < texts[t].count; i++) {
      uint32_t here = letter(at + i * 4);
      for (int n = 0; n < MOST_NAMED && texts[t].named[n].was; n++) if (texts[t].named[n].at == i) here = texts[t].named[n].was;
      hash = (hash ^ here) * 1099511628211ull;
    }
    if (hash != texts[t].hash) continue;
    for (int n = 0; n < MOST_NAMED && texts[t].named[n].was; n++) at[texts[t].named[n].at * 4 + 3] = (uint8_t)texts[t].named[n].now;  // All are below 256.
    changed++;
    break;
  }
  return changed;
}

// The stick in place of its words where a line starts with them, as the first line does. What it
// leaves free goes half to each end, as the lines are centred.
static void show_stick(uint8_t *at, int l, uint32_t count) {
  uint8_t old[LONGEST_PAGE + 1] = {0};  // A 0 ends each line.
  for (uint32_t i = 0; i < count; i++) old[i] = at[i * 4 + 3];
  // Letters are drawn a little over each other, so the pieces have as much between them as fits, up to two.
  const uint32_t words = colossus[l].stick_letters, gap = words < 7 ? 1 : 2, left = (words - 3 - 2 * gap) / 2;
  for (uint32_t start = 0, end; start < count; start = end + 1) {
    for (end = start; old[end]; end++) {}
    if (end - start < words || old[start] != old[0] || old[start + 1] != old[1]) continue;
    uint32_t to = start;
    for (uint32_t i = 0; i < left; i++) at[to++ * 4 + 3] = colossus[l].blank;
    for (int piece = 0; piece < 3; piece++) {
      at[to++ * 4 + 3] = colossus[l].own[3 + piece];
      for (uint32_t i = 0; i < gap && piece < 2; i++) at[to++ * 4 + 3] = colossus[l].blank;
    }
    for (uint32_t i = start + words; i < end; i++) at[to++ * 4 + 3] = old[i];
    while (to < end) at[to++ * 4 + 3] = colossus[l].blank;
  }
}

static int change_colossus(uint8_t *at, const uint8_t *end) {
  const uint32_t second = letter(at + 4), third = letter(at + 8);
  for (int l = 0; l < LANGUAGES; l++) for (int p = 0; p < PAGES; p++) {
    const uint32_t count = colossus[l].page[p].count;
    if (colossus[l].page[p].second != second || colossus[l].page[p].third != third || at + count * 4 > end) continue;
    uint64_t hash = 14695981039346656037ull;
    for (uint32_t i = 0; i < count; i++) hash = (hash ^ letter(at + i * 4)) * 1099511628211ull;
    if (hash != colossus[l].page[p].hash) continue;
    if (p == TITLE) {
      for (uint32_t i = 0; i < count; i++) for (int k = 0; k < TAKEN; k++) if (at[i * 4 + 3] == colossus[l].own[k]) { at[i * 4 + 3] = colossus[l].same[k]; break; }
    } else if (p == MOVES) show_stick(at, l, count);
    else if (p == PUNCHES) at[colossus[l].x_at * 4 + 3] = colossus[l].own[0], at[colossus[l].y_at * 4 + 3] = colossus[l].own[1];
    else at[colossus[l].a_at * 4 + 3] = colossus[l].own[2];
    return 1;
  }
  return 0;
}

static int change_all(uint32_t start, uint32_t end) {
  int changed = 0;
  const uint8_t *stop = GUEST_BASE + end;
  for (uint32_t at = start; at + 12 <= end; at += 4) {
    // A letter's number is small and never 0 here, which leaves out nearly all of memory.
    const uint8_t *second = GUEST_BASE + at + 4;
    if (second[0] | second[1] | second[2] || !second[3]) continue;
    changed += change(GUEST_BASE + at, stop) || change_colossus(GUEST_BASE + at, stop);
  }
  return changed;
}

void button_words_read(uint32_t address) {
  // The files start with these words, a kind of text file's. The longest of these is 33 KB.
  enum { LONGEST = 34 << 10 };
  static const uint8_t HEAD[] = {0, 0, 0, 4, 0, 0, 0, 0};
  uint32_t place = address & 0x3fffffffu;
  if (!pad_ps2_wanted() || (address & 3) || place < 0x10000000u || place + LONGEST > 0x14000000u || memcmp(GUEST_BASE + place, HEAD, sizeof HEAD)) return;
  int changed = change_all(place, place + LONGEST);
  if (changed) fprintf(stderr, "controllers: %d texts show the buttons they name\n", changed);
}

void button_words_again(void) {
  if (!pad_ps2_wanted()) return;
  int changed = change_all(0, 0x01800000u) + change_all(0x10000000u, 0x14000000u);
  if (changed) fprintf(stderr, "controllers: %d texts in the saved state show the buttons they name\n", changed);
}
