// EXPERIMENT for Sonic Unleashed (RSVE8P): the Werehog's own buttons, and what Chip says of them.
//
// Throwing. The game throws a crate or an enemy with b, the jump. While he holds one the
// buttons he hits with do nothing, so the left one (y) counts as the throw's too.
//
// Taking hold of things. The game does it with R, and asks for its sign over him each frame while
// there is a pole, a door or the like in reach (0x803245dc). With the modern style the button on the
// right, which otherwise hits, stands for R when pressed then (pad_ps2.c). Enemies have no sign.
//
// The dash. The game starts it when the stick is tilted twice, and it goes on until the stick is
// let go. With the modern style the right trigger starts it too while he moves, and that one goes
// on for as long as the trigger is held, as on the Xbox 360. Let go of the trigger, he is back at his
// plain run in a quarter of a second, as the game would hold him to that speed at once.
//
// Chip's lines. They are letters by number, so they can be written again with the letters a
// stage's sheet has. The line on the dash gets new words, and a picture of the trigger, painted
// in halves (pad_icons.c) over two letters that the lines on show never use. The game's words are
// kept in the same line's versions for other controllers, which are never shown, so a state
// saved with one style and loaded with the other gets the right ones.
//
// The shoulder buttons. Where the other buttons are signs, his lines on Sonic's quick step, on
// Super Sonic's and on letting the Werehog loose spell L1 and R1 out, with letters other words use
// too. They get letters no line shows instead, which pad_icons.c paints with the button or key.
#include <math.h>
#include <stdatomic.h>
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "cpu.h"
#include "guest_memory.h"
#include "input.h"
#include "pad_ps2.h"
#include "video_menu.h"
#include "werehog_moves.h"

// In the part of the Werehog that moves him (the object at 0x8086ebf8, + 2800).
enum { STATE = 4, PHASE = 8, STICK_TILTED = 44, TILTED_TWICE = 48, DASHING = 79, SPEED_X = 320, SPEED_Z = 328, STATE_RUNS = 2, PHASE_BRAKES = 10 };
static const float SLOWS = 0.6f;  // Each thirtieth of a second: from the dash's 12 to the run's 7.5 in a quarter.
static int by_trigger;  // Whether the trigger started the dash, and not the stick.
static float slowing;  // The speed he may still have after a dash, or 0.

static uint32_t word(const uint8_t *at) { return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3]; }

static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}

static _Atomic double prompted = -1;
void werehog_prompt(uint32_t sign) { if (sign == 1 || sign == 2) atomic_store(&prompted, seconds_now()); }
int werehog_target(void) { return atomic_load(&prompted) >= 0 && seconds_now() - atomic_load(&prompted) < 0.15; }

int werehog_throws(void) { return pad_ps2_wanted() && (input_buttons(0) & BUTTON_TWO); }

void werehog_dash(uint32_t movement) {
  if (!pad_ps2_werehog_modern()) return;
  const int held = (input_buttons(0) & BUTTON_WEREHOG_DASH) != 0;
  int dashing = rd32(movement + STATE) == STATE_RUNS && rd8(movement + DASHING);
  if (dashing) {
    slowing = 0;
    if (by_trigger && !held && (int32_t)rd32(movement + PHASE) < PHASE_BRAKES) {
      slowing = hypotf((float)single_to_double(rd32(movement + SPEED_X)), (float)single_to_double(rd32(movement + SPEED_Z)));
      wr8(movement + DASHING, 0);
      dashing = 0;
    }
  } else if (rd32(movement + STATE) != STATE_RUNS) slowing = 0;
  if (dashing && !by_trigger) return;  // The stick's goes as the game has it.
  const int starts = !dashing && rd32(movement + STICK_TILTED) && (held || rd32(movement + TILTED_TWICE));
  if (starts) by_trigger = held;
  wr32(movement + TILTED_TWICE, starts);
}

double werehog_slows(double most, double step) {
  slowing -= SLOWS * (float)step;
  if (slowing <= most) slowing = 0;
  return slowing > 0 ? slowing : most;
}

// Each language's letters in the order of the sheet of stage 111, the first being number 10. A
// space is one of them, written three times, and ~ stands for the letters painted with the
// trigger's halves. A / is a new line, number 0.
enum { FIRST = 10, MOST = 200, HEAD = 20 };
static const struct { const uint32_t *letters, *says; int halves[2]; } dash_lines[] = {
  {U"If youpresthABnjm,agi'ldDbJ!MvCSckwN-.YzWRTGOxH?LUPZ", U"Move the left analog stick and/press ~ to do a dash!", {23, 61}},
  {U"Si tuapesrlbonAf',D!PckdxmêM.Tvqgé-hzBWN?IyàEOj", U"Pousse le joystick analogique gauche/et appuie sur ~ pour courir !", {48, 49}},
  {U"Wen dumitA-Kopfsrg,ückLhDla!CSzwb", U"Drücke den linken Analog-Stick und dazu/~, um zu sprinten!", {38, 66}},
  {U"Premi lpusantAovqdz'gD!IcCSkOà.", U"Inclina la levetta analogica sinistra/e premi ~ per uno scatto!", {46, 37}},
  {U"¡Si pulsaeBotónAryvcdéáb!Mmh.VíjqgzPTf,WNk", U"¡Mueve el joystick analógico izquierdo/y pulsa ~ para dar un acelerón!", {49, 50}},
};
// Japanese, by number: スティックをたおして / ~をおすとダッシュができるよ！ Its sheet has over 200 letters.
static const uint32_t dash_japanese[] = {253, 91, 92, 93, 94, 95, 75, 61, 104, 76, 112, 113, 0, 60, 88, 75, 61, 76, 77, 78, 69, 105, 94, 106, 107, 108, 65, 109, 83, 84, 85};

// Writes a language's line as numbers. Returns how many, or 0 when a letter isn't in the sheet.
static int written(size_t language, uint32_t out[MOST], uint32_t *space) {
  if (language == sizeof dash_lines / sizeof *dash_lines) {
    memcpy(out, dash_japanese, sizeof dash_japanese);
    *space = 61;
    return sizeof dash_japanese / sizeof *dash_japanese;
  }
  int count = 0;
  for (const uint32_t *c = dash_lines[language].says; *c && count + 3 < MOST; c++) {
    if (*c == U'/') { out[count++] = 0; continue; }
    if (*c == U'~') { out[count++] = (uint32_t)dash_lines[language].halves[0], out[count++] = (uint32_t)dash_lines[language].halves[1]; continue; }
    uint32_t number = 0;
    for (uint32_t i = 0; dash_lines[language].letters[i] && !number; i++) if (dash_lines[language].letters[i] == *c) number = FIRST + i;
    if (!number) return 0;
    if (*c == U' ') *space = number;
    for (int i = 0; i < (*c == U' ' ? 3 : 1); i++) out[count++] = number;
  }
  return count;
}

// The letters of a page of a line, or 0 when it isn't there.
static uint8_t *page_of(uint8_t *file, size_t bytes, const char *line, const char *page, uint32_t *count) {
  size_t name = strlen(line), at = 0;
  while (at + name < bytes && memcmp(file + at, line, name)) at += 4;
  while (at + 12 < bytes && memcmp(file + at, page, 8)) at += 4;
  if (at + 12 >= bytes) return 0;
  *count = word(file + at + 8);
  return *count <= MOST && at + 12 + *count * 4 <= bytes ? file + at + 12 : 0;
}

static const struct { uint32_t start, end; } memories[] = {{0, 0x01800000u}, {0x10000000u, 0x14000000u}};

// Puts other letters in a page, and, when the game has read the file already, in its own copy.
static void put_letters(uint8_t *page, const uint32_t *letters, uint32_t count, int copies) {
  uint8_t was[MOST * 4], is[MOST * 4];
  memcpy(was, page, count * 4);
  for (uint32_t i = 0; i < count; i++) is[i * 4] = (uint8_t)(letters[i] >> 24), is[i * 4 + 1] = (uint8_t)(letters[i] >> 16), is[i * 4 + 2] = (uint8_t)(letters[i] >> 8), is[i * 4 + 3] = (uint8_t)letters[i];
  memcpy(page, is, count * 4);
  if (!copies) return;
  uint64_t start;
  memcpy(&start, was, sizeof start);
  for (size_t m = 0; m < sizeof memories / sizeof *memories; m++) {
    for (uint32_t at = memories[m].start; at + count * 4 <= memories[m].end; at += 4) {
      uint64_t here;
      memcpy(&here, GUEST_BASE + at, sizeof here);
      if (here == start && !memcmp(GUEST_BASE + at, was, count * 4)) memcpy(GUEST_BASE + at, is, count * 4);
    }
  }
}

static void rewrite(uint8_t *file, size_t bytes, int copies) {
  static const char PAGE[] = "no_00@@@";
  uint32_t count, spare_count[2];
  uint8_t *page = page_of(file, bytes, "ct_SG_09_CP_02_ps2", PAGE, &count);
  if (!page) return;  // Another stage's.
  int changed = 0;
  // Chip says to throw with the jump's sign, the last letter of the sheet in those lines.
  static const char *const throws[][2] = {{"ct_SG_09_CP_07_ps2", "no_01@@@"}, {"ct_SG_09_CP_08_ps2", PAGE}};
  uint32_t hits = 0, letters[MOST], last_count;
  uint8_t *hit = page_of(file, bytes, "ct_SG_08_CP_01_ps2", PAGE, &last_count);  // It has both hits' signs.
  for (uint32_t i = 0; hit && i < last_count; i++) if (word(hit + i * 4) > hits) hits = word(hit + i * 4);
  uint32_t square = hits - 1;
  for (int t = 0; t < 2 && hit; t++) {
    uint32_t length;
    uint8_t *line = page_of(file, bytes, throws[t][0], throws[t][1], &length);
    if (!line) continue;
    uint32_t cross = 0;
    for (uint32_t i = 0; i < length; i++) if ((letters[i] = word(line + i * 4)) > cross) cross = letters[i];
    if (cross == square) continue;  // Changed already.
    for (uint32_t i = 0; i < length; i++) if (letters[i] == cross) letters[i] = square;
    put_letters(line, letters, length, copies);
    changed++;
  }
  // The dash. Which language it is shows in how the line starts, the same in both.
  uint32_t now[MOST], new[MOST], space = 0;
  for (uint32_t i = 0; i < count; i++) now[i] = word(page + i * 4);
  int length = 0;
  size_t languages = sizeof dash_lines / sizeof *dash_lines + 1;
  for (size_t l = 0; l < languages; l++) {
    int size = written(l, new, &space);
    // Japanese starts the same for eight letters alone.
    if (size > HEAD && (uint32_t)size <= count && !memcmp(now, new, (l == languages - 1 ? 8 : HEAD) * 4)) { length = size; break; }
  }
  if (!length) {
    fprintf(stderr, "werehog: Chip's line on the dash isn't in a language known: left as it is\n");
    return;
  }
  // Spaces fill what is left: how many letters there are is told in more than one place.
  for (uint32_t i = (uint32_t)length; i < count; i++) new[i] = space;
  int ours = !memcmp(now, new, (size_t)count * 4), wanted = pad_ps2_werehog_modern();
  uint8_t *spare[2] = {page_of(file, bytes, "ct_SG_09_CP_02_cla", PAGE, &spare_count[0]), page_of(file, bytes, "ct_SG_09_CP_02_cub", PAGE, &spare_count[1])};
  if (ours != wanted && spare[0] && spare[1] && spare_count[0] + spare_count[1] >= count) {
    uint32_t first = count < spare_count[0] ? count : spare_count[0];
    uint8_t game[MOST * 4];
    memcpy(game, page, count * 4);
    for (uint32_t i = 0; !wanted && i < count; i++) new[i] = word(i < first ? spare[0] + i * 4 : spare[1] + (i - first) * 4);
    put_letters(page, new, count, copies);
    if (wanted) {  // Kept only now: in Japanese the other versions say the same, so they were just written over too.
      memcpy(spare[0], game, first * 4);
      memcpy(spare[1], game + first * 4, (count - first) * 4);
    }
    changed++;
  }
  if (changed) fprintf(stderr, "werehog: Chip's lines changed (%d), the dash's is %s\n", changed, wanted ? "the trigger's" : "the game's");
}

// The lines that spell L1 and R1 out, and in each stage and language the letters they do it with:
// L and R, the 1 after both, and the two letters each button gets instead. Those are the halves of
// its picture, or, where a sheet has too few to spare, the whole of it and a space.
enum { QUICK_STEP, UNLEASH, SUPER_SONIC };
static const struct { int kind; const char *line, *page; } shoulder_lines[] = {
  {QUICK_STEP, "ct_SG_17_CP_01_ps2", "no_00@@@"}, {UNLEASH, "ct_SG_08_CP_14_ps2", "no_00@@@"},
  {SUPER_SONIC, "ct_SG_23_CP_01_ps2", "no_02@@@"}, {SUPER_SONIC, "ct_SG_23_CP_03_ps2", "no_00@@@"},
};
static const struct {
  int kind;
  uint32_t was[2], one, now[2][2];
  uint32_t modern;  // R1's with the modern style, whose dash takes the other (German has one letter to spare).
} shoulders[] = {
  {QUICK_STEP, {110, 111}, 114, {{26, 59}, {60, 97}}},  // stg012, JPN
  {QUICK_STEP, {52, 53}, 54, {{53, 17}, {18, 51}}},  // stg012, US
  {QUICK_STEP, {55, 43}, 56, {{23, 36}, {56, 57}}},  // stg012, FRA
  {QUICK_STEP, {58, 43}, 59, {{52, 23}, {38, 54}}},  // stg012, GER
  {QUICK_STEP, {53, 43}, 54, {{33, 54}, {23, 53}}},  // stg012, ITA
  {QUICK_STEP, {55, 47}, 56, {{23, 56}, {57, 26}}},  // stg012, SPA
  {QUICK_STEP, {78, 82}, 85, {{30, 37}, {41, 42}}},  // stg031, JPN
  {QUICK_STEP, {43, 44}, 45, {{10, 20}, {28, 44}}},  // stg031, US
  {QUICK_STEP, {40, 41}, 42, {{10, 41}, {42, 50}}},  // stg031, FRA
  {QUICK_STEP, {46, 48}, 49, {{32, 20}, {49, 46}}},  // stg031, GER
  {QUICK_STEP, {37, 38}, 39, {{28, 38}, {39, 40}}},  // stg031, ITA
  {QUICK_STEP, {40, 41}, 44, {{23, 41}, {44, 45}}},  // stg031, SPA
  {UNLEASH, {241, 249}, 258, {{230, 240}, {241, 242}}},  // stg111, JPN
  {UNLEASH, {58, 51}, 66, {{51, 12}, {66, 12}}},  // stg111, US
  {UNLEASH, {64, 67}, 73, {{47, 66}, {67, 73}}},  // stg111, FRA
  {UNLEASH, {32, 43}, 71, {{71, 13}, {38, 13}}, 43},  // stg111, GER
  {UNLEASH, {58, 63}, 69, {{63, 62}, {64, 69}}},  // stg111, ITA
  {UNLEASH, {65, 64}, 70, {{20, 63}, {64, 70}}},  // stg111, SPA
  {SUPER_SONIC, {105, 107}, 111, {{59, 62}, {63, 64}}},  // stg175, JPN
  {SUPER_SONIC, {46, 34}, 49, {{34, 41}, {49, 47}}},  // stg175, US
  {SUPER_SONIC, {33, 10}, 50, {{35, 52}, {39, 50}}},  // stg175, FRA
  {SUPER_SONIC, {48, 16}, 52, {{37, 43}, {44, 52}}},  // stg175, GER
  {SUPER_SONIC, {47, 10}, 50, {{37, 39}, {41, 43}}},  // stg175, ITA
  {SUPER_SONIC, {50, 20}, 54, {{37, 45}, {54, 52}}},  // stg175, SPA
};
enum { SHOULDERS = sizeof shoulders / sizeof *shoulders, SHOULDER_LINES = sizeof shoulder_lines / sizeof *shoulder_lines };

static void name_shoulders(uint8_t *file, size_t bytes, int which, int copies) {
  uint32_t count, letters[MOST];
  uint8_t *page = page_of(file, bytes, shoulder_lines[which].line, shoulder_lines[which].page, &count);
  if (!page) return;
  for (int s = 0; s < SHOULDERS; s++) {
    if (shoulders[s].kind != shoulder_lines[which].kind) continue;
    int found[2] = {0}, changed = 0;
    for (uint32_t i = 0; i < count; i++) letters[i] = word(page + i * 4);
    for (uint32_t i = 0; i + 1 < count; i++) {
      for (int b = 0; b < 2; b++) {
        uint32_t other = b ? shoulders[s].modern : 0, first = other && pad_ps2_werehog_modern() ? other : shoulders[s].now[b][0], second = shoulders[s].now[b][1];
        int spelt = letters[i] == shoulders[s].was[b] && letters[i + 1] == shoulders[s].one;
        int ours = letters[i + 1] == second && (letters[i] == shoulders[s].now[b][0] || (other && letters[i] == other));
        if (!spelt && !ours) continue;
        found[b]++;
        changed |= letters[i] != first || letters[i + 1] != second;
        letters[i] = first, letters[++i] = second;
        break;
      }
    }
    if (found[0] != 1 || found[1] != 1) continue;  // Another stage's, or another language's.
    if (changed) {
      put_letters(page, letters, count, copies);
      fprintf(stderr, "controllers: Chip's line %s shows the shoulder buttons\n", shoulder_lines[which].line);
    }
    return;
  }
}

enum { FILE_BYTES = 80 << 10 };  // The longest of the six languages.
void werehog_advice(uint32_t address) {
  uint32_t place = address & 0x3fffffffu;
  if (pad_ps2_wanted() && !(address & 3) && place >= 0x10000000u && place + FILE_BYTES <= 0x14000000u) {
    rewrite(GUEST_BASE + place, FILE_BYTES, 0);
    for (int i = 0; i < SHOULDER_LINES; i++) name_shoulders(GUEST_BASE + place, FILE_BYTES, i, 0);
  }
}

void werehog_advice_again(void) {
  if (!pad_ps2_wanted()) return;
  // The file starts with sixteen bytes and this line.
  static const char FIRST_LINE[] = "ct_SG_09_CP_01_wii";
  for (uint32_t at = 0x10000010u; at + FILE_BYTES <= 0x14000000u; at += 4) {
    if (memcmp(GUEST_BASE + at, "ct_S", 4)) continue;
    if (!memcmp(GUEST_BASE + at, FIRST_LINE, sizeof FIRST_LINE - 1)) rewrite(GUEST_BASE + at - 16, FILE_BYTES, 1);
    for (int i = 0; i < SHOULDER_LINES; i++) {
      if (!memcmp(GUEST_BASE + at, shoulder_lines[i].line, strlen(shoulder_lines[i].line))) name_shoulders(GUEST_BASE + at, FILE_BYTES, i, 1);
    }
  }
}
