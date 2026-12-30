// Sonic Unleashed's button pictures as another controller's, or the keyboard's (pad_icons.h).
//
// The images are known by their size and every byte of them, as they sit in the game's
// files (one_wii/work/KeyMain.onz and others: "ui_key_02.gvr", the Classic Controller's
// strip). In a strip the buttons stand apart, so each run of columns with something drawn
// in it is one button, left to right. Each is cleared and drawn again, white on clear as
// the game's are: the game tints them as it draws.
//
// Which modern button stands for a Classic one depends on where the game is, as the
// PlayStation 2 layout (pad_ps2.c) maps them: in menus Cross accepts (a) and Circle goes
// back (b); as Sonic, Cross jumps (b), Circle boosts (x), Square crouches (y), Triangle is a;
// as the Werehog, Circle is y and Square x. The pictures follow it, so an image is drawn
// again when that changes.
//
// The Wii's images give a button some 25 pixels, which a screen of today shows as a blur. So
// an image with buttons is made several times larger before they are painted (enlarge).
//
// The PlayStation has two sets, the DualShock 4's and the DualSense's, and so has Nintendo, the
// Switch Pro Controller's and the Wii Classic Controller's. With the keyboard chosen
// each is the key, or mouse button, that does it (key_map.c).
#include <math.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "input.h"
#include "key_map.h"
#include "button_words.h"
#include "pad_icons.h"
#include "pad_ps2.h"
#include "sharp_letters.h"
#include "sharp_menus.h"

static atomic_int style_chosen = PAD_ICONS_XBOX, keys_used;

void pad_icons_style(int style) {
  if (style >= 0 && style < PAD_ICONS_STYLES) atomic_store(&style_chosen, style);
}
int pad_icons_chosen(void) { return atomic_load(&style_chosen); }
int pad_icons_keys_now(void) { return atomic_load(&keys_used); }
void pad_icons_keys_used(int keys) {
  // A controller that went off took the player's remote with it, and the game stops until it is
  // back: playing with the keyboard and mouse brings it back.
  if (keys && !input_connected(0) && key_map_wanted()) {
    input_connect(0, 1);
    fprintf(stderr, "controllers: player 1 goes on with the keyboard and mouse\n");
  }
  if (atomic_exchange(&keys_used, keys) == keys || pad_icons_chosen() == PAD_ICONS_KEYBOARD) return;
  fprintf(stderr, "pad icons: the %s in use\n", keys ? "keyboard or mouse is" : "controller is");
}
int pad_icons_style_now(void) { return atomic_load(&keys_used) ? PAD_ICONS_KEYBOARD : pad_icons_chosen(); }
static atomic_int older_shown[PAD_ICONS_STYLES];
int pad_icons_has_older(int style) { return style == PAD_ICONS_PLAYSTATION || style == PAD_ICONS_SWITCH; }
void pad_icons_older(int style, int older) { atomic_store(&older_shown[style], older && pad_icons_has_older(style)); }
int pad_icons_set(int style) {
  if (!atomic_load(&older_shown[style])) return style;
  return style == PAD_ICONS_PLAYSTATION ? PAD_ICONS_PS4 : PAD_ICONS_WII;
}
static int pad_icons_set_now(void) { return pad_icons_set(pad_icons_style_now()); }
const char *pad_icons_style_name(int style) {
  static const char *const names[PAD_ICONS_STYLES] = {"xbox", "switch", "playstation", "teclado"};
  return style >= 0 && style < PAD_ICONS_STYLES ? names[style] : names[PAD_ICONS_XBOX];
}

// The letters on the face buttons, bottom, right, left and top: an Xbox controller's, and a
// Nintendo one's, which has them the other way round.
static const char *const face_letters[2][4] = {{"A", "B", "X", "Y"}, {"B", "A", "Y", "X"}};

static void label(UiCanvas *canvas, float cx, float cy, float size, const char *text, uint32_t color) {
  UiTextStyle style = {.size = size, .bold = 1, .condensed = 1, .color = color, .align = UI_ALIGN_CENTER};
  ui_text(canvas, cx, cy, text, &style);
}

static const char *shoulder_words(int set, int button) {
  static const char *const xbox[] = {[PAD_SHOULDER_L] = "LB", [PAD_SHOULDER_R] = "RB", [PAD_TRIGGER_L] = "LT", [PAD_TRIGGER_R] = "RT"};
  static const char *const nintendo[] = {[PAD_SHOULDER_L] = "L", [PAD_SHOULDER_R] = "R", [PAD_TRIGGER_L] = "ZL", [PAD_TRIGGER_R] = "ZR"};
  static const char *const sony[] = {[PAD_SHOULDER_L] = "L1", [PAD_SHOULDER_R] = "R1", [PAD_TRIGGER_L] = "L2", [PAD_TRIGGER_R] = "R2"};
  return set == PAD_ICONS_PLAYSTATION || set == PAD_ICONS_PS4 ? sony[button] : set == PAD_ICONS_SWITCH || set == PAD_ICONS_WII ? nintendo[button] : xbox[button];
}

// Which modern button sends a Classic Controller button where the game is now.
enum { CLASSIC_A, CLASSIC_B, CLASSIC_X, CLASSIC_Y, CLASSIC_L, CLASSIC_R, CLASSIC_ZL, CLASSIC_ZR, CLASSIC_PLUS, CLASSIC_MINUS, CLASSIC_PAD, CLASSIC_STICK, CLASSIC_KEEP, CLASSIC_DASH, CLASSIC_HOLD };

static PadPhysical physical_for(int classic, int place) {
  switch (classic) {
  case CLASSIC_L: return PAD_SHOULDER_L;
  case CLASSIC_R: return PAD_SHOULDER_R;
  case CLASSIC_ZL: return PAD_TRIGGER_L;
  case CLASSIC_ZR: case CLASSIC_DASH: return PAD_TRIGGER_R;
  case CLASSIC_HOLD: return pad_ps2_werehog_modern() ? PAD_FACE_RIGHT : PAD_SHOULDER_R;  // Poles, doors and the like.
  case CLASSIC_PLUS: return PAD_START;
  case CLASSIC_MINUS: return PAD_SELECT;
  case CLASSIC_PAD: return PAD_DPAD;
  case CLASSIC_STICK: return PAD_STICK;
  default: break;
  }
  int werehog = place == PAD_PS2_WEREHOG || place == PAD_PS2_HINT_WEREHOG;
  // A Nintendo controller accepts with its A, on the right, and goes back with B (pad_ps2.c).
  int nintendo = pad_icons_style_now() == PAD_ICONS_SWITCH;
  if (nintendo && place == PAD_PS2_MENUS && classic <= CLASSIC_B) return classic == CLASSIC_A ? PAD_FACE_RIGHT : PAD_FACE_BOTTOM;
  if (nintendo && classic == CLASSIC_A && (place == PAD_PS2_HINT_SONIC || place == PAD_PS2_HINT_WEREHOG)) return PAD_FACE_RIGHT;
  if (place == PAD_PS2_MENUS) {
    static const PadPhysical menu[] = {[CLASSIC_A] = PAD_FACE_BOTTOM, [CLASSIC_B] = PAD_FACE_RIGHT, [CLASSIC_X] = PAD_FACE_TOP, [CLASSIC_Y] = PAD_FACE_LEFT};
    return menu[classic];
  }
  // Under a hint Cross answers with a, and the hint's words speak of play.
  if (classic == CLASSIC_A) return place == PAD_PS2_HINT_SONIC || place == PAD_PS2_HINT_WEREHOG ? PAD_FACE_BOTTOM : PAD_FACE_TOP;
  if (classic == CLASSIC_B) return PAD_FACE_BOTTOM;
  int swapped = !werehog && pad_ps2_modern();  // Modern Sonic boosts (x) with the left one.
  if (classic == CLASSIC_X) return swapped ? PAD_FACE_LEFT : PAD_FACE_RIGHT;
  return swapped ? PAD_FACE_RIGHT : PAD_FACE_LEFT;  // y
}

// The game's images with buttons in them. An image is known by its size and the hash of
// every byte of it (FNV-1a, 64 bits), one for each language it comes in; the buttons sit in
// a part of it, in one or more bands one above the other, each band holding a row of them.
enum { MOST_BUTTONS = 8, MOST_HASHES = 12 };
typedef struct {
  const char *name;
  uint32_t width, height;
  uint64_t bytes_hash[MOST_HASHES];
  uint32_t left, top, right, bottom;  // Where the buttons are: right and bottom just past.
  int bands, buttons;                 // Bands from top to bottom, and the buttons in each.
  int classic[MOST_BUTTONS];          // Left to right, then band after band.
  int solid;                          // Filled in the game's, in light and dark, not white.
  int grid;                           // The buttons split each band evenly, instead of standing apart.
  int quick;                          // Asks for a button in a moment: the game is being played while it shows.
} Known;
// How the buttons split a band: whole ones as near as can be, or the shards of broken ones.
enum { GRID_BROKEN = 1, GRID_WHOLE };

// The medal list's image in each language but French, whose second row has one button less.
#define MEDAL_LIST 0x3046f59cf3d7a7aeull, 0x1781a618f30d6125ull, 0x645a3a2730050d2aull, 0x3ae4aa9bf9b38fb9ull, 0x3cd473fae274450full

static const Known known[] = {
  // The Classic Controller's: a, b, L, R, +, the d-pad, x.
  {"ui_key_02 (Classic Controller strip)", 256, 32, {0x80500ece77dbf360ull}, 0, 0, 256, 32, 1, 7,
   {CLASSIC_A, CLASSIC_B, CLASSIC_L, CLASSIC_R, CLASSIC_PLUS, CLASSIC_PAD, CLASSIC_X}},
  // The GameCube controller's: A, B, L, R, START, the d-pad, X.
  {"ui_key_03 (GameCube controller strip)", 256, 32, {0xa688b8f205b96cfbull}, 0, 0, 256, 32, 1, 7,
   {CLASSIC_A, CLASSIC_B, CLASSIC_L, CLASSIC_R, CLASSIC_PLUS, CLASSIC_PAD, CLASSIC_X}},
  // The stick's: still, pressed and turning (the world map's "Turn"), before their words in
  // each language.
  {"ui_key_04 (stick strip)", 256, 32,
   {0x36d59cd162f24adaull, 0xee34db909f0cb163ull, 0x41ae55d70fba2824ull, 0x6ea55bdd4ac461c9ull, 0xd4113ee7716a7548ull,
    0xd06deb952609a68cull, 0xa1f9375ff52e9f82ull},
   0, 0, 100, 32, 1, 3,
   {CLASSIC_STICK, CLASSIC_STICK, CLASSIC_STICK}},
  // The footer's words in each language, with the remote's A, B, + and - before them, one
  // above the other (the screens before a game is loaded show these).
  {"ui_key_00 (footer words)", 256, 128,
   {0x1d291048388917c9ull, 0xa72a2ce08179f767ull, 0xf1de61f889245d03ull, 0xb5a433dba976bbd6ull, 0x1a93f40541157d86ull,
    0x4ecd68cb7192f2abull, 0x4271f0fb722b7994ull, 0xcdd91c413911034bull, 0x2921a00ff8577c75ull, 0xd1448c598c34385eull,
    0xffc95b778114f9eaull},
   0, 0, 33, 128, 4, 1, {CLASSIC_A, CLASSIC_B, CLASSIC_PLUS, CLASSIC_MINUS}},
  // The options screen's: words, then the PlayStation 2's Cross and Circle, the remote's A
  // and B, the Classic Controller's a and b, and the GameCube controller's A and B.
  {"ui_option_key (options screen)", 256, 128, {0x33faad856bbc65a5ull}, 0, 96, 200, 121, 1, 8,
   {CLASSIC_A, CLASSIC_B, CLASSIC_A, CLASSIC_B, CLASSIC_A, CLASSIC_B, CLASSIC_A, CLASSIC_B}},
  // Its d-pads, under the words for choosing: the PlayStation 2's, the remote's and the
  // GameCube controller's.
  {"ui_option_key2 (options screen d-pads)", 128, 128, {0x38d66f7ed0b4c6feull}, 0, 101, 128, 128, 1, 3,
   {CLASSIC_PAD, CLASSIC_PAD, CLASSIC_PAD}},
  // The world map's: +, L (whole and as a tab), -, R (whole and as a tab), grey and filled.
  {"world map's shoulder buttons", 256, 32, {0x1e9d7468972408d6ull}, 0, 0, 256, 32, 1, 6,
   {CLASSIC_PLUS, CLASSIC_L, CLASSIC_L, CLASSIC_MINUS, CLASSIC_R, CLASSIC_R}, 1},
  // The quick-time events' Classic Controller buttons, grey and round: a and b above x and
  // y, whole and, in the second, cracked as they break when pressed.
  {"cp_wii_qte03 (quick-time buttons)", 128, 128, {0x53a7c13a68ccf93bull}, 0, 0, 128, 128, 2, 2,
   {CLASSIC_A, CLASSIC_B, CLASSIC_X, CLASSIC_Y}, 1, 0, 1},
  // Their shards touch, so the buttons are the image's quarters.
  {"cp_wii_qte04 (quick-time buttons, broken)", 128, 128, {0x85cdaf376814a91aull, 0x6510725b4db22b57ull}, 0, 0, 128, 128, 2, 2,
   {CLASSIC_A, CLASSIC_B, CLASSIC_X, CLASSIC_Y}, 1, GRID_BROKEN},
  // The GameCube controller's A and B above L and R, whole and broken: the only L and R there are.
  {"cp_wii_qte05 (quick-time L and R)", 128, 128, {0x123a9f80493484a0ull}, 0, 0, 128, 128, 2, 2,
   {CLASSIC_A, CLASSIC_B, CLASSIC_L, CLASSIC_R}, 1, GRID_WHOLE, 1},
  {"cp_wii_qte06 (quick-time L and R, broken)", 128, 128, {0x59929119aa17b49cull}, 0, 0, 128, 128, 2, 2,
   {CLASSIC_A, CLASSIC_B, CLASSIC_L, CLASSIC_R}, 1, GRID_BROKEN},
  // The Werehog's quick-time buttons for the Classic Controller: a, b, x, y in a row.
  {"cp_ev_qte_cla (Werehog quick-time buttons)", 256, 64, {0xda15a5baa6933546ull}, 0, 0, 256, 64, 1, 4,
   {CLASSIC_A, CLASSIC_B, CLASSIC_X, CLASSIC_Y}, 1, 0, 1},
  // The Werehog's R, for poles, doors and the like, over its glow (HOLD_ below).
  {"cp_ev_aa_cla02 (Werehog R button)", 128, 128, {0x9e7e5b3d86be3817ull}, 0, 0, 128, 60, 1, 1, {CLASSIC_HOLD}, 1},
  // Super Sonic's b and x for the Classic Controller in the last battle.
  {"bcp_sso_aa01 (Super Sonic b button)", 64, 64, {0x62de40d2f80f22a4ull}, 0, 0, 64, 64, 1, 1, {CLASSIC_B}, 1},
  {"bcp_sso_aa02 (Super Sonic x button)", 64, 64, {0x7cdf8db4a784c548ull}, 0, 0, 64, 64, 1, 1, {CLASSIC_X}, 1},
  // The bubbles over places in a stage where Sonic must crouch or slide, and so on: the
  // Nunchuk's Z and the Classic Controller's y above the remote's B and an arrow. Only y is
  // the Classic Controller's.
  {"cp_so_aa01 (Sonic's action bubbles)", 128, 128, {0x792e68fcd41e5a8bull}, 0, 0, 128, 128, 2, 2,
   {CLASSIC_KEEP, CLASSIC_Y, CLASSIC_KEEP, CLASSIC_KEEP}, 1},
  // Beside them, the Classic Controller's R and L for stepping aside (the sticks and the
  // GameCube controller's R and L under them are left as they are).
  {"cp_so_aa02 (Sonic's R and L bubbles)", 128, 128, {0x892f2d4f4d4b2cbcull}, 56, 0, 128, 60, 2, 1, {CLASSIC_R, CLASSIC_L}, 1},
  // The talk prompt over people in towns: the remote's A and the Classic Controller's a
  // (the GameCube controller's A under them is left as it is).
  {"ui_cap_talk_bottun (talk prompt)", 64, 64, {0x45d5f0a788993f7aull, 0x2d9113650e985b02ull, 0xab927d0e98fa22a0ull}, 0, 0, 64, 32, 1, 2,
   {CLASSIC_A, CLASSIC_A}, 1},
  // The Werehog's results: the remote's A, B and d-pad, the Classic Controller's b and a, and
  // the GameCube controller's A, B and d-pad, above their words in each language.
  {"cp_ev_result2_key (Werehog results)", 256, 64,
   {0x976190126489a6adull, 0xa8235d5f286617dfull, 0xcc1d01f36bb8366full, 0xc0fd675dd68fd353ull, 0x295ab75d0ba21d5dull, 0x8dedeaaf781ab0a7ull},
   0, 0, 176, 22, 1, 8,
   {CLASSIC_A, CLASSIC_B, CLASSIC_PAD, CLASSIC_B, CLASSIC_A, CLASSIC_A, CLASSIC_B, CLASSIC_PAD}, 0, GRID_WHOLE},
  // The medals' list: B and the d-pad of the remote and of the Classic Controller, before the
  // word for going back, and under them the GameCube controller's.
  {"ui_ml_navi (medal list)", 256, 64, {MEDAL_LIST, 0x38b9d629be5e3cabull}, 0, 4, 130, 34, 1, 4, {CLASSIC_B, CLASSIC_PAD, CLASSIC_B, CLASSIC_PAD}},
  {"ui_ml_navi (medal list, second row)", 256, 64, {MEDAL_LIST}, 0, 36, 72, 64, 1, 2, {CLASSIC_B, CLASSIC_PAD}},
  {"ui_ml_navi (medal list, second row in French)", 256, 64, {0x38b9d629be5e3cabull}, 0, 36, 72, 64, 1, 1, {CLASSIC_B}},
  // The remote's A and B alone, as a stage is chosen and in boxes.
  {"ui_key01_wii (A)", 32, 32, {0x4b99c0b777a6a524ull}, 0, 0, 32, 32, 1, 1, {CLASSIC_A}, 1},
  {"ui_fs_ctrlicon (A)", 32, 32, {0xc29c03e414bb0a76ull}, 0, 0, 32, 32, 1, 1, {CLASSIC_A}, 1},
  {"ui_ctrl_focus01 (A)", 32, 32, {0xf35903f0856e6599ull}, 0, 0, 32, 32, 1, 1, {CLASSIC_A}, 1},
  {"ui_ctrl_focus02 (B)", 32, 32, {0xccd8ee5dd140525bull}, 0, 0, 32, 32, 1, 1, {CLASSIC_B}, 1},
  {"ui_mf_minus (scrolling)", 32, 32, {0x907c39d02211c37aull}, 0, 0, 32, 32, 1, 1, {CLASSIC_MINUS}, 1},
};
enum { KNOWN = sizeof known / sizeof known[0] };

// The Classic Controller's left stick, drawn leaning one way after another where the game asks
// for it to be pushed, shaken or turned: the Werehog's levers and doors, and Super Sonic. On
// the keyboard each is the four keys that move, with the ones for that way lit; on a controller,
// its own stick leaning as far as the game's. The red arrows beside them are drawn again, sharp.
// A stick's `foot` is where the middle of its base is, across, counted in halves from its left.
enum { UP = 1, DOWN = 2, LEFT = 4, RIGHT = 8, SLIGHTLY = 16, MOST_STICKS = 16, MOST_ARROWS = 3 };
enum { ARROW_NONE, ARROW_SIDES, ARROW_AROUND, ARROW_UP, ARROW_DOWN, ARROW_HEAD };
typedef struct {
  const char *name;
  uint32_t width, height;
  uint64_t bytes_hash;
  struct { uint8_t left, top, right, bottom, ways, foot; } sticks[MOST_STICKS];  // Right and bottom are the last ones.
  struct { uint8_t left, top, right, bottom, kind; } arrows[MOST_ARROWS];
} Sticks;
static const Sticks leaning[] = {
  {"cp_ev_aa_cla01 (Werehog's stick)", 256, 128, 0x8f901c3abf17d313ull,
   {{2, 5, 39, 33, LEFT, 43}, {51, 4, 86, 34, 0, 36}, {96, 4, 135, 34, RIGHT, 35}, {139, 4, 173, 34, 0, 35}, {178, 4, 211, 34, UP | SLIGHTLY, 34}, {215, 4, 249, 34, UP, 35},
    {6, 44, 42, 71, DOWN, 37}, {55, 42, 92, 70, DOWN | LEFT, 41}, {102, 43, 142, 70, LEFT, 45}, {155, 41, 192, 71, UP | LEFT, 40}, {206, 42, 242, 71, UP, 37},
    {6, 79, 44, 108, UP | RIGHT, 36}, {56, 80, 97, 108, RIGHT, 36}, {106, 82, 144, 109, DOWN | RIGHT, 36}},
   {{164, 79, 220, 92, ARROW_SIDES}, {166, 101, 218, 126, ARROW_AROUND}, {232, 100, 248, 124, ARROW_UP}}},
  {"cp_ev_aa_cla012 (Werehog's stick, pulled)", 128, 64, 0xa87789b3333cc186ull, {{2, 5, 35, 34, DOWN | SLIGHTLY, 34}, {40, 5, 73, 34, DOWN, 34}},
   {{80, 3, 116, 32, ARROW_DOWN}}},
  {"bcp_sso_10 (Super Sonic's stick)", 256, 64, 0xf6b390384da750f6ull, {{2, 1, 67, 48, LEFT, 78}, {81, 1, 140, 48, 0, 60}, {158, 1, 224, 48, RIGHT, 56}}},
  // Gaia Colossus, held by Dark Gaia: pull the stick down. Its arrow is an image of its own, laid over the stick.
  {"bcp_sso_08 (the Colossus's stick)", 128, 64, 0x9e8f92e606e5844full, {{1, 5, 62, 55, 0, 62}, {66, 7, 126, 59, DOWN, 61}}},
  {"bcp_sso_09 (its arrow)", 32, 32, 0x8da9c338550ea402ull, {{0}}, {{3, 5, 28, 27, ARROW_HEAD}}},
};

// The letters of Chip's advice, 256 by 256, a sheet for each stage and language. His words come
// in four versions on the disc, one for each controller; pad_ps2.c has the game show the
// PlayStation 2's, whose cross, square, circle and triangle are letters used for nothing else.
// Where each one's box is, so the button or key it stands for can be painted there.
enum { SIGN_CROSS, SIGN_SQUARE, SIGN_CIRCLE, SIGN_TRIANGLE, SIGNS, SIGN_WIDE = 23, SIGN_HIGH = 19, LETTERS_WIDE = 256 };
static const struct { uint64_t bytes_hash; struct { int16_t left, top; } sign[SIGNS]; } letters[] = {
  {0x1dd36137d4061ec3ull, {{232, 236}, {-1}, {-1}, {-1}}},  // stg011, JPN
  {0x84e6d09f1e997b63ull, {{-1}, {0, 0}, {23, 0}, {-1}}},  // stg011, JPN
  {0x19c92d434f9190d3ull, {{-1}, {185, 59}, {-1}, {-1}}},  // stg012, JPN
  {0xd8aa0a0fe4e8c6f3ull, {{-1}, {139, 98}, {-1}, {-1}}},  // stg021, JPN
  {0x4c15c85a3a81d9a3ull, {{232, 137}, {-1}, {-1}, {-1}}},  // stg031, JPN
  {0x066e3c8f800cc813ull, {{-1}, {-1}, {93, 79}, {-1}}},  // stg051, JPN
  {0x13cf3bef588e44b3ull, {{87, 118}, {134, 118}, {157, 118}, {180, 118}}},  // stg111, JPN
  {0x893211fbc288c553ull, {{70, 157}, {-1}, {23, 157}, {-1}}},  // stg175, JPN
  {0xc7d5f1fbe254c6f3ull, {{61, 61}, {85, 61}, {110, 61}, {-1}}},  // stg011, US
  {0x43ea98b00cd09753ull, {{-1}, {190, 20}, {-1}, {-1}}},  // stg012, US
  {0xde698a7b86a0b3f3ull, {{-1}, {45, 40}, {-1}, {-1}}},  // stg021, US
  {0x4f6d87d7e75b64c3ull, {{0, 61}, {-1}, {-1}, {-1}}},  // stg031, US
  {0xd0fa01d093b68263ull, {{-1}, {-1}, {71, 40}, {-1}}},  // stg051, US
  {0x537ba13e9711e743ull, {{-1}, {-1}, {-1}, {-1}}},  // stg111, JPN, its first sheet
  {0xa929dcec73fa6233ull, {{130, 61}, {154, 61}, {179, 61}, {203, 61}}},  // stg111, US
  {0xa6d392144c5feda3ull, {{185, 40}, {-1}, {142, 40}, {-1}}},  // stg175, US
  {0x1b287d0884d5cf53ull, {{172, 61}, {197, 61}, {221, 61}, {-1}}},  // stg011, FRA
  {0x536a1f8f2d5bf2e3ull, {{-1}, {183, 20}, {-1}, {-1}}},  // stg012, FRA
  {0xa56fe48d0bce0373ull, {{-1}, {57, 40}, {-1}, {-1}}},  // stg021, FRA
  {0x587c3188f5dc4a73ull, {{131, 40}, {-1}, {-1}, {-1}}},  // stg031, FRA
  {0xe43913d8bcdee273ull, {{-1}, {-1}, {34, 40}, {-1}}},  // stg051, FRA
  {0x2a4ed14d342676d3ull, {{49, 81}, {0, 81}, {25, 81}, {74, 81}}},  // stg111, FRA
  {0x53d6545922b02933ull, {{168, 40}, {-1}, {124, 40}, {-1}}},  // stg175, FRA
  {0x3f06835545936683ull, {{110, 61}, {152, 61}, {176, 61}, {-1}}},  // stg011, GER
  {0xf3093137d583dd93ull, {{-1}, {214, 20}, {-1}, {-1}}},  // stg012, GER
  {0xba5f892fb078b863ull, {{-1}, {177, 40}, {-1}, {-1}}},  // stg021, GER
  {0xb00413d029205203ull, {{224, 40}, {-1}, {-1}, {-1}}},  // stg031, GER
  {0xe4abd1d21c058473ull, {{-1}, {-1}, {136, 40}, {-1}}},  // stg051, GER
  {0x1cedc575dc7ef9f3ull, {{214, 61}, {0, 81}, {25, 81}, {49, 81}}},  // stg111, GER
  {0x31059c3fb36c1de3ull, {{225, 40}, {-1}, {182, 40}, {-1}}},  // stg175, GER
  {0x30f8b17b553ea193ull, {{61, 61}, {86, 61}, {110, 61}, {-1}}},  // stg011, ITA
  {0x7ddc1397efdf54d3ull, {{-1}, {126, 20}, {-1}, {-1}}},  // stg012, ITA
  {0xcdfb8f598e04b023ull, {{-1}, {46, 40}, {-1}, {-1}}},  // stg021, ITA
  {0x1c1e5c631a5dea43ull, {{73, 40}, {-1}, {-1}, {-1}}},  // stg031, ITA
  {0x7025c0b7a8d23db3ull, {{-1}, {-1}, {219, 20}, {-1}}},  // stg051, ITA
  {0x229ec5e9dc060833ull, {{182, 61}, {207, 61}, {231, 61}, {0, 81}}},  // stg111, ITA
  {0x2e24a51d27028dc3ull, {{190, 40}, {-1}, {146, 40}, {-1}}},  // stg175, ITA
  {0x4d4ac77e71b21b13ull, {{44, 61}, {68, 61}, {93, 61}, {-1}}},  // stg011, SPA
  {0x1e6ae2e054a68b33ull, {{-1}, {225, 20}, {-1}, {-1}}},  // stg012, SPA
  {0x51a9d75483470c63ull, {{-1}, {125, 40}, {-1}, {-1}}},  // stg021, SPA
  {0x142ae86a96332f83ull, {{214, 40}, {-1}, {-1}, {-1}}},  // stg031, SPA
  {0xdefa6e5322f44b13ull, {{-1}, {-1}, {152, 40}, {-1}}},  // stg051, SPA
  {0x6047bb6e25ccf843ull, {{185, 61}, {210, 61}, {0, 81}, {25, 81}}},  // stg111, SPA
  {0x7c2df1fc36a68123ull, {{31, 61}, {-1}, {216, 40}, {-1}}},  // stg175, SPA
};

// On stage 111's sheets, two letters that the lines shown never use, whose boxes take the halves
// of the picture of the Werehog's dash (werehog_moves.c has the words around it). The game draws
// each letter OVERLAP quarters of its pixels over the one before, and a little
// of what is beside its box, so each half stops at the middle of that.
enum { OVERLAP = 29 };
typedef struct { int left, top, wide, high, lower; } Half;  // `lower`: how much lower its box really is, in quarters, so two from different rows line up.
static const struct { uint64_t bytes_hash; Half half[2]; } dash_letters[] = {
  {0x537ba13e9711e743ull, {{0, 22, 23, 20}, {116, 61, 23, 20, 1}}},     // JPN
  {0xa929dcec73fa6233ull, {{189, 0, 19, 20}, {111, 61, 19, 20, -1}}},    // US
  {0x2a4ed14d342676d3ull, {{120, 40, 23, 21, 2}, {143, 40, 21, 21, 2}}},   // FRA
  {0x1cedc575dc7ef9f3ull, {{191, 20, 19, 20, 1}, {196, 61, 18, 20, -1}}},   // GER
  {0x229ec5e9dc060833ull, {{78, 40, 23, 21, 2}, {182, 20, 16, 20, 1}}},    // ITA
  {0x6047bb6e25ccf843ull, {{124, 40, 24, 21, 2}, {148, 40, 20, 21, 2}}},   // SPA
};

// The same for L1 and R1, which some of his lines name: the letters werehog_moves.c gives them, two
// halves for each, or one letter for all of it. German's R1 has another with the Werehog's modern style.
static const struct { uint64_t bytes_hash; Half half[2][2], modern; } shoulder_letters[] = {
  {0x19c92d434f9190d3ull, {{{152, 0, 23, 20}, {139, 59, 23, 20}}, {{162, 59, 23, 20}, {0, 137, 23, 20, 2}}}},  // stg012, JPN
  {0x43ea98b00cd09753ull, {{{231, 40, 20, 21, 2}, {95, 0, 19, 20}}, {{114, 0, 19, 20}, {195, 40, 19, 21, 2}}}},  // stg012, US
  {0x536a1f8f2d5bf2e3ull, {{{188, 0, 19, 20}, {146, 20, 19, 20, 1}}, {{17, 61, 19, 20, -1}, {36, 61, 19, 20, -1}}}},  // stg012, FRA
  {0xf3093137d583dd93ull, {{{218, 40, 20, 21, 2}, {197, 0, 19, 20}}, {{195, 20, 19, 20, 1}, {0, 61, 19, 20, -1}}}},  // stg012, GER
  {0x7ddc1397efdf54d3ull, {{{106, 20, 20, 20, 1}, {17, 61, 19, 20, -1}}, {{192, 0, 18, 20}, {0, 61, 17, 20, -1}}}},  // stg012, ITA
  {0x1e6ae2e054a68b33ull, {{{190, 0, 20, 20}, {36, 61, 19, 20, -1}}, {{55, 61, 19, 20, -1}, {0, 20, 18, 20, 1}}}},  // stg012, SPA
  {0x4c15c85a3a81d9a3ull, {{{190, 0, 23, 20}, {93, 20, 23, 19, -1}}, {{185, 20, 24, 19, -1}, {209, 20, 23, 19, -1}}}},  // stg031, JPN
  {0x4f6d87d7e75b64c3ull, {{{0, 0, 20, 20}, {153, 0, 19, 20}}, {{29, 20, 19, 20, 1}, {71, 40, 19, 21, 2}}}},  // stg031, US
  {0x587c3188f5dc4a73ull, {{{0, 0, 23, 20}, {0, 40, 19, 21, 2}}, {{19, 40, 19, 21, 2}, {155, 40, 19, 21, 2}}}},  // stg031, FRA
  {0xb00413d029205203ull, {{{106, 20, 20, 20, 1}, {147, 0, 19, 20}}, {{147, 40, 18, 21, 2}, {93, 40, 17, 21, 2}}}},  // stg031, GER
  {0x1c1e5c631a5dea43ull, {{{22, 20, 19, 20, 1}, {196, 20, 19, 20, 1}}, {{215, 20, 19, 20, 1}, {234, 20, 19, 20, 1}}}},  // stg031, ITA
  {0x142ae86a96332f83ull, {{{203, 0, 19, 20}, {0, 40, 19, 21, 2}}, {{50, 40, 19, 21, 2}, {69, 40, 19, 21, 2}}}},  // stg031, SPA
  {0x13cf3bef588e44b3ull, {{{93, 79, 23, 19, -2}, {70, 98, 23, 20, 1}}, {{93, 98, 23, 20, 1}, {116, 98, 23, 20, 1}}}},  // stg111, JPN
  {0xa929dcec73fa6233ull, {{{176, 40, 20, 21, 2}}, {{228, 61, 19, 20, -1}}}},  // stg111, US
  {0x2a4ed14d342676d3ull, {{{101, 40, 19, 21, 2}, {190, 61, 19, 20, -1}}, {{209, 61, 19, 20, -1}, {98, 81, 19, 20}}}},  // stg111, FRA
  {0x1cedc575dc7ef9f3ull, {{{74, 81, 18, 20}}, {{191, 20, 19, 20, 1}}}, {38, 40, 19, 21, 2}},  // stg111, GER
  {0x229ec5e9dc060833ull, {{{145, 61, 19, 20, -1}, {127, 61, 18, 20, -1}}, {{164, 61, 18, 20, -1}, {25, 81, 18, 20}}}},  // stg111, ITA
  {0x6047bb6e25ccf843ull, {{{139, 0, 19, 20}, {130, 61, 19, 20, -1}}, {{149, 61, 19, 20, -1}, {49, 81, 19, 20}}}},  // stg111, SPA
  {0x893211fbc288c553ull, {{{139, 59, 22, 19}, {171, 59, 24, 20}}, {{195, 59, 23, 20}, {218, 59, 23, 20}}}},  // stg175, JPN
  {0xa6d392144c5feda3ull, {{{127, 20, 19, 20, 1}, {19, 40, 19, 21, 2}}, {{166, 40, 19, 21, 2}, {124, 40, 18, 21, 2}}}},  // stg175, US
  {0x53d6545922b02933ull, {{{132, 20, 23, 20, 1}, {192, 40, 20, 21, 2}}, {{204, 20, 19, 20, 1}, {149, 40, 19, 21, 2}}}},  // stg175, FRA
  {0x31059c3fb36c1de3ull, {{{173, 20, 23, 20, 1}, {38, 40, 19, 21, 2}}, {{57, 40, 19, 21, 2}, {206, 40, 19, 21, 2}}}},  // stg175, GER
  {0x2e24a51d27028dc3ull, {{{166, 20, 24, 20, 1}, {209, 20, 19, 20, 1}}, {{0, 40, 19, 21, 2}, {36, 40, 19, 21, 2}}}},  // stg175, ITA
  {0x7c2df1fc36a68123ull, {{{169, 20, 23, 20, 1}, {72, 40, 19, 21, 2}}, {{0, 61, 19, 20, -1}, {198, 40, 18, 21, 2}}}},  // stg175, SPA
};

// The sheets of the Werehog's mission cards and of the moves he learns, and the letters that
// button_words.c puts where they name a button: x, y, a and R, painted as tall as their words.
static const struct { uint64_t bytes_hash; struct { int left, top, wide, high; } sign[WORD_BUTTONS]; } word_sheets[] = {
  {0x9d8a270257bb1d53ull, {{53, 185, 21, 19}, {0, 185, 21, 19}, {74, 185, 21, 19}, {96, 185, 21, 19}}},  // missions, JPN
  {0x3cb577c9ffd07563ull, {{117, 61, 23, 19}, {0, 61, 23, 19}, {25, 61, 23, 19}, {49, 61, 23, 19}}},  // missions, US
  {0x6ec16d3cee725053ull, {{36, 61, 23, 19}, {61, 61, 23, 19}, {85, 61, 23, 19}, {110, 61, 23, 19}}},  // missions, FRA
  {0xb62f0f3e67591003ull, {{136, 61, 23, 19}, {161, 61, 23, 19}, {186, 61, 23, 19}, {229, 61, 23, 19}}},  // missions, GER
  {0xb8b9612dd497ba33ull, {{117, 62, 23, 19}, {0, 62, 23, 19}, {25, 62, 23, 19}, {49, 62, 23, 19}}},  // missions, ITA
  {0xafe718084a6b7bf3ull, {{36, 61, 23, 19}, {61, 61, 23, 19}, {85, 61, 23, 19}, {110, 61, 23, 19}}},  // missions, SPA
  {0xd7e7d5b74362ce03ull, {{209, 42, 20, 16}, {188, 42, 20, 16}, {172, 42, 15, 16}, {211, 82, 15, 16}}},  // results, JPN
  {0x4070fcfcc7991ce3ull, {{96, 61, 20, 16}, {74, 61, 20, 16}, {53, 61, 20, 16}, {222, 84, 15, 16}}},  // results, US
  {0x64f530e62fe2f643ull, {{122, 61, 20, 16}, {143, 61, 20, 16}, {102, 61, 19, 16}, {0, 101, 16, 16}}},  // results, FRA
  {0x89a58d2a960c2263ull, {{159, 61, 20, 16}, {202, 61, 20, 16}, {181, 61, 20, 16}, {103, 101, 16, 16}}},  // results, GER
  {0x5e5ef1c0c5526bb3ull, {{149, 61, 20, 16}, {130, 61, 19, 16}, {93, 84, 12, 16}, {229, 84, 16, 16}}},  // results, ITA
  {0x1f29be7f97f44363ull, {{158, 61, 20, 16}, {137, 61, 20, 16}, {116, 61, 20, 16}, {45, 101, 16, 16}}},  // results, SPA
};

// The sheets of the Gaia Colossus' cards, where Sonic's buttons punch: x, y and a, three letters
// for the stick between two arrows, or the keys that dodge, and one to leave with nothing in it.
enum { COLOSSUS_STICK = 3, COLOSSUS_BLANK = 6, COLOSSUS_SIGNS };
static const struct { uint64_t bytes_hash; struct { int left, top, wide, high; } sign[COLOSSUS_SIGNS]; } colossus_sheets[] = {
  {0x251730bccd2d6a83ull, {{196, 83, 22, 18}, {109, 102, 22, 18}, {147, 21, 17, 20}, {43, 64, 16, 15}, {65, 64, 16, 15}, {87, 64, 15, 15}, {0, 0, 8, 11}}},  // JPN
  {0xc224766bca7186f3ull, {{114, 2, 20, 19}, {153, 2, 19, 19}, {134, 2, 19, 19}, {22, 2, 19, 19}, {41, 2, 20, 19}, {195, 2, 19, 19}}},  // US
  {0x38ac6b756dae7183ull, {{122, 2, 19, 19}, {212, 2, 20, 19}, {163, 2, 19, 19}, {22, 2, 19, 19}, {41, 2, 20, 19}, {194, 2, 18, 19}}},  // FRA
  {0xa8f31e38552c44c3ull, {{113, 2, 19, 19}, {213, 2, 20, 19}, {155, 2, 19, 19}, {21, 2, 19, 19}, {40, 2, 20, 19}, {195, 2, 18, 19}}},  // GER
  {0xfa8663991a75af03ull, {{121, 2, 19, 19}, {192, 2, 20, 19}, {102, 2, 19, 19}, {22, 2, 19, 19}, {41, 2, 20, 19}, {175, 2, 17, 19}}},  // ITA
  {0x6b45ba118e7cca93ull, {{121, 2, 19, 19}, {193, 2, 20, 19}, {102, 2, 19, 19}, {22, 2, 19, 19}, {41, 2, 20, 19}, {175, 2, 18, 19}}},  // SPA
};

static uint64_t fnv(const uint8_t *data, uint32_t bytes) {
  uint64_t value = 1469598103934665603ull;
  for (uint32_t i = 0; i < bytes; i++) value = (value ^ data[i]) * 1099511628211ull;
  return value;
}

// Where the console has painted an image, so a change of pictures draws it again.
enum { PLACES = 64 };
static struct { uint32_t address; int quick; } painted[PLACES];
static int painted_count;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

// When a quick-time button was last seen on the screen, and how many images of them there are.
static _Atomic double quick_at = -1;
static atomic_int quick_images;
static double now_seconds(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}
int pad_icons_quick_time(void) { return now_seconds() - atomic_load(&quick_at) < 0.1 && atomic_load(&quick_at) >= 0; }

static uint64_t pictures_now(void) {
  int style = pad_icons_style_now();
  return 1 + (uint64_t)style * 16 + (pad_icons_set_now() != style ? 128 : 0) + (uint64_t)pad_ps2_place() + (pad_ps2_werehog_modern() ? 8 : 0) + (pad_ps2_quick_ps2() ? 64 : 0) + (style == PAD_ICONS_KEYBOARD ? (uint64_t)key_map_serial() << 8 : 0);
}

uint64_t pad_icons_key(uint32_t address) {
  if (!pad_ps2_wanted()) return 0;
  pthread_mutex_lock(&lock);
  int found = 0;
  for (int i = 0; i < painted_count && !found; i++) found = painted[i].address == address;
  pthread_mutex_unlock(&lock);
  return found ? pictures_now() * 0x9e3779b97f4a7c15ull : 0;
}

// Whether the image here is of quick-time buttons. Asked at each change of settings between draws.
int pad_icons_quick_image(uint32_t address) {
  if (!atomic_load(&quick_images)) return 0;
  pthread_mutex_lock(&lock);
  int quick = 0;
  for (int i = 0; i < painted_count && !quick; i++) quick = painted[i].quick && painted[i].address == address;
  pthread_mutex_unlock(&lock);
  return quick;
}
void pad_icons_quick_shown(void) { atomic_store(&quick_at, now_seconds()); }

// With the lock held.
static void count_quick_images(void) {
  int count = 0;
  for (int i = 0; i < painted_count; i++) count += painted[i].quick != 0;
  atomic_store(&quick_images, count);
}

static void remember(uint32_t address, const char *name, int quick) {
  pthread_mutex_lock(&lock);
  int i = 0;
  while (i < painted_count && painted[i].address != address) i++;
  if (i == painted_count) {
    if (painted_count == PLACES) i = 0;  // Full: the oldest goes.
    else painted_count++;
    fprintf(stderr, "pad icons: %s at %08x drawn as %s buttons\n", name, address,
            pad_icons_style_name(pad_icons_style_now()));
  }
  painted[i].address = address;
  painted[i].quick = quick;
  count_quick_images();
  pthread_mutex_unlock(&lock);
}

// Another image is at this address now.
static void forget(uint32_t address) {
  pthread_mutex_lock(&lock);
  for (int i = 0; i < painted_count; i++) if (painted[i].address == address) { painted[i] = painted[--painted_count]; break; }
  count_quick_images();
  pthread_mutex_unlock(&lock);
}

void pad_icons_file(const char *name, const char *variable, char *path, size_t size) {
  const char *named = getenv(variable);
  if (named && *named) { snprintf(path, size, "%s", named); return; }
  const char *settings = getenv("WII_RECOMP_VIDEO_SETTINGS");
  int folder = 0;
  if (settings && *settings) {
    const char *slash = strrchr(settings, '/'), *back = strrchr(settings, '\\');
    if (back > slash) slash = back;
    if (slash) folder = (int)(slash - settings) + 1;
  }
  snprintf(path, size, "%.*s%s", folder, folder ? settings : "", name);
}

// The pictures, each drawn once, large, and scaled down when pasted. They are laid out in a
// box 64 units high, SHARP pixels to a unit.
enum { BROKEN = 16, PICTURES = 32, SHARP = 6 };
typedef struct { uint32_t width, height; uint8_t *pixels; } Sprite;  // Not multiplied by alpha.
static Sprite made[PAD_ICONS_SETS][PICTURES];
static pthread_mutex_t made_lock = PTHREAD_MUTEX_INITIALIZER;

static void sized(UiCanvas *canvas, int width, int height) {
  ui_canvas_size(canvas, width * SHARP, height * SHARP);
  canvas->scale = SHARP;
}

// Draws a button's picture in the box, as large as fits and in the middle.
static void put_sprite(const Sprite *sprite, uint8_t *rgba, uint32_t width, int left, int top, int w, int h) {
  const uint8_t *from = sprite->pixels;
  int sw = (int)sprite->width, sh = (int)sprite->height;
  float scale = fminf((float)w / sw, (float)h / sh);
  int dw = (int)lroundf(sw * scale), dh = (int)lroundf(sh * scale);
  if (dw < 1) dw = 1;
  if (dh < 1) dh = 1;
  int x0 = left + (w - dw) / 2, y0 = top + (h - dh) / 2;
  // Each pixel the mean of points of the picture as close together as its own pixels, each
  // blended from its four nearest, colours weighed by their alpha.
  int points = (int)ceilf(1 / scale);
  if (points > 8) points = 8;
  for (int y = 0; y < dh; y++) {
    for (int x = 0; x < dw; x++) {
      float sum[4] = {0};
      for (int j = 0; j < points; j++) {
        for (int i = 0; i < points; i++) {
          float u = ((float)x + (i + 0.5f) / points) / scale - 0.5f, v = ((float)y + (j + 0.5f) / points) / scale - 0.5f;
          u = fminf(fmaxf(u, 0), (float)sw - 1), v = fminf(fmaxf(v, 0), (float)sh - 1);
          int u0 = (int)u, v0 = (int)v, u1 = u0 + 1 < sw ? u0 + 1 : u0, v1 = v0 + 1 < sh ? v0 + 1 : v0;
          float fu = u - u0, fv = v - v0;
          const int at[4] = {v0 * sw + u0, v0 * sw + u1, v1 * sw + u0, v1 * sw + u1};
          const float weight[4] = {(1 - fu) * (1 - fv), fu * (1 - fv), (1 - fu) * fv, fu * fv};
          for (int n = 0; n < 4; n++) {
            const uint8_t *p = from + (size_t)at[n] * 4;
            float a = p[3] * weight[n];
            for (int c = 0; c < 3; c++) sum[c] += p[c] * a;
            sum[3] += a;
          }
        }
      }
      uint8_t *to = rgba + ((size_t)(y0 + y) * width + (x0 + x)) * 4;
      for (int c = 0; c < 3; c++) to[c] = sum[3] > 0 ? (uint8_t)fminf(255, sum[c] / sum[3] + 0.5f) : 0;
      to[3] = (uint8_t)fminf(255, sum[3] / (points * points) + 0.5f);
    }
  }
}

// The Xbox and Nintendo buttons are dark and glossy with the mark in colour, after the Xbox
// Series controller's (A green, B red, X blue, Y yellow, LB, RB, LT, RT, the menu and view
// buttons, the d-pad and the stick).
static const uint32_t SHADOW_TOP = UI_RGBA(0, 0, 0, 0x60), SHADOW_BOTTOM = UI_RGBA(0, 0, 0, 0xb0);
static const uint32_t RIM_TOP = UI_RGBA(0x70, 0x70, 0x72, 0xff), RIM_BOTTOM = UI_RGBA(0x08, 0x08, 0x08, 0xff);
static const uint32_t FACE_TOP = UI_RGBA(0x12, 0x12, 0x13, 0xff), FACE_BOTTOM = UI_RGBA(0x36, 0x36, 0x38, 0xff);
static const uint32_t SHINE_TOP = UI_RGBA(0xff, 0xff, 0xff, 0x48), SHINE_BOTTOM = UI_RGBA(0xff, 0xff, 0xff, 0x00);
static const uint32_t WHITE = UI_RGBA(0xf4, 0xf4, 0xf4, 0xff);

// A round button d across with its top left at x, y: a shadow below, a rim lit from above,
// a hollow face and a gleam at its top.
static void dark_disc(UiCanvas *c, float x, float y, float d) {
  ui_fill_box(c, x + 1, y + 2.5f, d - 2, d - 2.5f, d / 2, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, x + 1, y + 1, d - 2, d - 3, d / 2, RIM_TOP, RIM_BOTTOM);
  float in = d * 0.085f;
  ui_fill_box(c, x + 1 + in, y + 1 + in, d - 2 - 2 * in, d - 3 - 2 * in, d / 2, FACE_TOP, FACE_BOTTOM);
  ui_fill_box(c, x + d * 0.25f, y + d * 0.1f, d * 0.5f, d * 0.2f, d * 0.1f, SHINE_TOP, SHINE_BOTTOM);
}

static void words_within(UiCanvas *c, float cx, float cy, float size, float room, const char *text, uint32_t color) {
  UiTextStyle measure = {.size = size * SHARP, .bold = 1, .condensed = 1};
  float wide = ui_text_width(text, &measure) / SHARP;
  label(c, cx, cy, wide > room ? size * room / wide : size, text, color);
}

// A pill of words.
static void dark_pill(UiCanvas *c, float w, float h, const char *text) {
  float r = h * 0.22f;
  ui_fill_box(c, 1, 2.5f, w - 2, h - 3, r, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, 1, 1, w - 2, h - 3, r, RIM_TOP, RIM_BOTTOM);
  ui_fill_box(c, 4, 4, w - 8, h - 9, r * 0.7f, UI_RGBA(0x38, 0x38, 0x3a, 0xff), UI_RGBA(0x14, 0x14, 0x14, 0xff));
  ui_fill_box(c, 6, 4.5f, w - 12, h * 0.26f, r * 0.5f, SHINE_TOP, SHINE_BOTTOM);
  words_within(c, w / 2, h / 2 - 1, h * 0.62f, w - 14, text, WHITE);
}

// The PlayStation's cross, circle, square and triangle in lines, s from their middle to an edge.
static void sign(UiCanvas *c, int face, float cx, float cy, float s, float line, uint32_t color) {
  switch (face) {
  case PAD_FACE_BOTTOM:
    ui_line(c, cx - s, cy - s, cx + s, cy + s, line, color);
    ui_line(c, cx - s, cy + s, cx + s, cy - s, line, color);
    break;
  case PAD_FACE_RIGHT: ui_line_box(c, cx - s * 1.12f, cy - s * 1.12f, s * 2.24f, s * 2.24f, s * 1.12f, line, color); break;
  case PAD_FACE_LEFT: ui_line_box(c, cx - s, cy - s, 2 * s, 2 * s, line * 0.4f, line, color); break;
  case PAD_FACE_TOP: {
    const float top = cy - s * 1.15f, base = cy + s * 0.72f, half = s * 1.12f;
    ui_line(c, cx, top, cx - half, base, line, color);
    ui_line(c, cx - half, base, cx + half, base, line, color);
    ui_line(c, cx + half, base, cx, top, line, color);
    break;
  }
  default: break;
  }
}

// The plastic of the two PlayStation controllers and the Wii's, from its outline in: the
// DualShock 4's charcoal, the DualSense's white and the Classic Controller's, whose A and B are
// hollow and so darker above; what is written on it, and the marks' colours,
// which on the DualSense are all the same grey.
enum { PLASTIC_PS4, PLASTIC_PS5, PLASTIC_WII, PLASTIC_WII_HOLLOW, PLASTICS };
typedef struct { uint32_t outline, rim_top, rim_bottom, top, bottom, ink, mark[4]; } Plastic;
static const Plastic plastics[PLASTICS] = {
  {UI_RGBA(0x10, 0x11, 0x14, 0xff), UI_RGBA(0x9a, 0x9e, 0xa8, 0xff), UI_RGBA(0x3a, 0x3d, 0x44, 0xff), UI_RGBA(0x4a, 0x4d, 0x56, 0xff), UI_RGBA(0x26, 0x28, 0x2e, 0xff), UI_RGBA(0xf2, 0xf4, 0xf6, 0xff),
   {UI_RGBA(0x7c, 0xa8, 0xf0, 0xff), UI_RGBA(0xf4, 0x62, 0x6a, 0xff), UI_RGBA(0xe4, 0x92, 0xd6, 0xff), UI_RGBA(0x44, 0xd0, 0xb0, 0xff)}},
  {UI_RGBA(0x2c, 0x30, 0x38, 0xff), UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0xa8, 0xae, 0xba, 0xff), UI_RGBA(0xfa, 0xfb, 0xfd, 0xff), UI_RGBA(0xd8, 0xdc, 0xe4, 0xff), UI_RGBA(0x2c, 0x30, 0x38, 0xff),
   {UI_RGBA(0x6c, 0x70, 0x78, 0xff), UI_RGBA(0x6c, 0x70, 0x78, 0xff), UI_RGBA(0x6c, 0x70, 0x78, 0xff), UI_RGBA(0x6c, 0x70, 0x78, 0xff)}},
  {UI_RGBA(0x46, 0x4e, 0x5a, 0xff), UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0xb4, 0xbb, 0xc6, 0xff), UI_RGBA(0xfd, 0xfe, 0xfe, 0xff), UI_RGBA(0xdc, 0xe1, 0xe8, 0xff), UI_RGBA(0x58, 0x62, 0x70, 0xff), {0}},
  {UI_RGBA(0x46, 0x4e, 0x5a, 0xff), UI_RGBA(0xa4, 0xac, 0xb8, 0xff), UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0xb8, 0xbf, 0xca, 0xff), UI_RGBA(0xee, 0xf1, 0xf5, 0xff), UI_RGBA(0x46, 0x4e, 0x5a, 0xff), {0}},
};

static void plastic_box(UiCanvas *c, const Plastic *p, float x, float y, float w, float h, float r) {
  ui_fill_box(c, x, y, w, h, r, p->outline, p->outline);
  ui_fill_box(c, x + 2.6f, y + 2.6f, w - 5.2f, h - 5.2f, r - 2.6f, p->rim_top, p->rim_bottom);
  ui_fill_box(c, x + 4.4f, y + 4.4f, w - 8.8f, h - 8.8f, r - 4.4f, p->top, p->bottom);
}

// Four keys pointing at the middle.
static void plastic_pad(UiCanvas *c, const Plastic *p) {
  static const UiPoint key[] = {{-9, -29}, {9, -29}, {9, -14}, {0, -5}, {-9, -14}}, arrow[] = {{0, -24.5f}, {3.6f, -20}, {-3.6f, -20}};
  for (int way = 0; way < 4; way++) {
    UiPoint turned[5], mark[3];
    const float cosine = way == 0 ? 1 : way == 2 ? -1 : 0, sine = way == 1 ? 1 : way == 3 ? -1 : 0;
    for (int i = 0; i < 5; i++) turned[i] = (UiPoint){32 + key[i].x * cosine - key[i].y * sine, 32 + key[i].x * sine + key[i].y * cosine};
    for (int i = 0; i < 3; i++) mark[i] = (UiPoint){32 + arrow[i].x * cosine - arrow[i].y * sine, 32 + arrow[i].x * sine + arrow[i].y * cosine};
    ui_fill_shape(c, turned, 5, 2.4f, p->outline, p->outline);
    ui_fill_shape(c, turned, 5, 0.4f, p->rim_top, p->rim_bottom);
    // Its face, the same shape a little smaller.
    float mx = 0, my = 0;
    for (int i = 0; i < 5; i++) mx += turned[i].x / 5, my += turned[i].y / 5;
    for (int i = 0; i < 5; i++) turned[i] = (UiPoint){mx + (turned[i].x - mx) * 0.84f, my + (turned[i].y - my) * 0.84f};
    ui_fill_shape(c, turned, 5, 0.3f, p->top, p->bottom);
    ui_fill_shape(c, mark, 3, 0.5f, p->ink, p->ink);
  }
}

// OPTIONS and SHARE or CREATE: a small upright button under its word, on the DualShock 4, or
// under its sign, three lines or three rays, on the DualSense.
static void plastic_small(UiCanvas *c, const Plastic *p, int start, int ps4) {
  if (ps4) {
    ui_fill_box(c, 0, 1, 64, 20, 5, UI_RGBA(0x10, 0x11, 0x14, 0xe0), UI_RGBA(0x10, 0x11, 0x14, 0xe0));
    words_within(c, 32, 11, 19, 60, start ? "OPTIONS" : "SHARE", p->ink);
  } else {
    const uint32_t light = UI_RGBA(0xf4, 0xf6, 0xf8, 0xff);
    for (int pass = 0; pass < 2; pass++) {
      const float thick = pass ? 3 : 7;
      for (int i = -1; i <= 1; i++) {
        if (start) ui_line(c, 22, 11 + (float)i * 6, 42, 11 + (float)i * 6, thick, pass ? light : p->outline);
        else ui_line(c, 32 + (float)i * 6, 17, 32 + (float)i * 11, i ? 7 : 4, thick, pass ? light : p->outline);
      }
    }
  }
  plastic_box(c, p, 20, 24, 24, 39, 12);
}

// The Classic Controller's d-pad, one piece with a line on each arm, and its stick, round in
// an eight-sided hole and as low in its box as the others' (dark_stick).
static void wii_pad(UiCanvas *c, const Plastic *p) {
  static const float inset[] = {0, 2.6f, 4.4f};
  const uint32_t colour[][2] = {{p->outline, p->outline}, {p->rim_top, p->rim_bottom}, {p->top, p->bottom}};
  for (int layer = 0; layer < 3; layer++) {
    const float in = inset[layer], long_side = 63 - 2 * in, short_side = 23 - 2 * in, round = 5 - in * 0.7f;
    // The upright arm shaded from end to end; the other as much as the middle of it, so they are one.
    uint32_t between[2];
    for (int end = 0; end < 2; end++) {
      const float share = (end ? 0.5f + short_side / long_side / 2 : 0.5f - short_side / long_side / 2);
      between[end] = 0;
      for (int byte = 0; byte < 4; byte++) {
        const float from = (float)(colour[layer][0] >> byte * 8 & 255), to = (float)(colour[layer][1] >> byte * 8 & 255);
        between[end] |= (uint32_t)lroundf(from + (to - from) * share) << byte * 8;
      }
    }
    ui_fill_box(c, 20.5f + in, 0.5f + in, short_side, long_side, round, colour[layer][0], colour[layer][1]);
    ui_fill_box(c, 0.5f + in, 20.5f + in, long_side, short_side, round, between[0], between[1]);
  }
  for (int side = -1; side <= 1; side += 2) {
    const float near = 32 + (float)side * 14, far = 32 + (float)side * 23;
    ui_line(c, 32, near, 32, far, 3, p->ink), ui_line(c, near, 32, far, 32, 3, p->ink);
  }
}

static void wii_stick(UiCanvas *c, const Plastic *p) {
  const float x = 32, y = 38;
  UiPoint hole[8];
  static const struct { float size; uint32_t top, bottom; } rings[] = {
    {29.5f, UI_RGBA(0x46, 0x4e, 0x5a, 0xff), UI_RGBA(0x46, 0x4e, 0x5a, 0xff)}, {26.5f, UI_RGBA(0x86, 0x8f, 0x9c, 0xff), UI_RGBA(0xd6, 0xdb, 0xe2, 0xff)}};
  for (int ring = 0; ring < 2; ring++) {
    for (int i = 0; i < 8; i++) hole[i] = (UiPoint){x + rings[ring].size * sinf((float)i * 0.785398f), y - rings[ring].size * cosf((float)i * 0.785398f)};
    ui_fill_shape(c, hole, 8, 1.5f, rings[ring].top, rings[ring].bottom);
  }
  plastic_box(c, p, x - 21.5f, y - 21.5f, 43, 43, 21.5f);
  ui_line_box(c, x - 13, y - 13, 26, 26, 13, 1.8f, UI_RGBA(0x9a, 0xa3, 0xb0, 0xff));
}

// A button as it breaks: a pale edge and cracks across it, in a box w wide and h high.
static void cracks(UiCanvas *c, float w, float h, float round) {
  ui_line_box(c, 1, 1, w - 2, h - 3, round, 3, UI_RGBA(0xd8, 0xd8, 0xdc, 0xff));
  static const float crack[][4] = {{30, 29, 12, 19}, {12, 19, 6, 33}, {30, 29, 47, 12}, {47, 12, 57, 24}, {30, 29, 43, 53},
                                   {30, 29, 15, 46}, {43, 53, 52, 47}, {38, 21, 47, 12}, {20, 37, 9, 42}};
  for (int pass = 0; pass < 2; pass++)
    for (unsigned i = 0; i < sizeof crack / sizeof crack[0]; i++)
      ui_line(c, crack[i][0] * w / 64, crack[i][1] * h / 64, crack[i][2] * w / 64, crack[i][3] * h / 64, pass ? 1.6f : 3.4f,
              pass ? UI_RGBA(0xf0, 0xf0, 0xf4, 0xff) : UI_RGBA(0x10, 0x10, 0x14, 0x90));
}

// The face buttons' letters, the Xbox Series' in their colours and Nintendo's all white.
static void face_mark(UiCanvas *c, PadPhysical face, int style, float cx, float cy, float r) {
  static const uint32_t colour[] = {UI_RGBA(0x54, 0xbc, 0x4c, 0xff), UI_RGBA(0xee, 0x4c, 0x3e, 0xff), UI_RGBA(0x3c, 0x90, 0xec, 0xff),
                                    UI_RGBA(0xf4, 0xc4, 0x22, 0xff)};
  int nintendo = style == PAD_ICONS_SWITCH;
  UiTextStyle letters = {.size = r * 1.45f, .bold = 1, .color = nintendo ? WHITE : colour[face], .align = UI_ALIGN_CENTER};
  ui_text(c, cx, cy + r * 0.04f, face_letters[nintendo][face], &letters);
}

// The d-pad: two dark arms, a hollow in the middle and a small arrow on each arm.
static void dark_pad(UiCanvas *c) {
  const float d = 64, arm = 22, a = (d - arm) / 2, r = 5;
  ui_fill_box(c, a, 3.5f, arm, d - 5, r, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, 2, a + 1.5f, d - 4, arm, r, SHADOW_TOP, SHADOW_BOTTOM);
  // Lighter than the round buttons: it sits on the dark footers by itself.
  ui_fill_box(c, a, 2, arm, d - 5, r, UI_RGBA(0x9c, 0x9c, 0xa0, 0xff), UI_RGBA(0x10, 0x10, 0x10, 0xff));
  ui_fill_box(c, 2, a, d - 4, arm, r, UI_RGBA(0x8c, 0x8c, 0x90, 0xff), UI_RGBA(0x10, 0x10, 0x10, 0xff));
  ui_fill_box(c, a + 2.5f, 4.5f, arm - 5, d - 10, r * 0.6f, UI_RGBA(0x4e, 0x4e, 0x52, 0xff), UI_RGBA(0x1c, 0x1c, 0x1e, 0xff));
  ui_fill_box(c, 4.5f, a + 2.5f, d - 9, arm - 5, r * 0.6f, UI_RGBA(0x48, 0x48, 0x4c, 0xff), UI_RGBA(0x1c, 0x1c, 0x1e, 0xff));
  ui_fill_box(c, d / 2 - 6, d / 2 - 6, 12, 12, 6, UI_RGBA(0x0c, 0x0c, 0x0c, 0xff), UI_RGBA(0x22, 0x22, 0x22, 0xff));
  const uint32_t arrow = UI_RGBA(0xe0, 0xe0, 0xe4, 0xff);
  const float m = d / 2, t = 4, n = 10;  // Half an arrow's width, and how far in from the end it sits.
  ui_line(c, m - t, n + t, m, n, 2, arrow), ui_line(c, m, n, m + t, n + t, 2, arrow);
  ui_line(c, m - t, d - n - t - 1, m, d - n - 1, 2, arrow), ui_line(c, m, d - n - 1, m + t, d - n - t - 1, 2, arrow);
  ui_line(c, n + t, m - t, n, m, 2, arrow), ui_line(c, n, m, n + t, m + t, 2, arrow);
  ui_line(c, d - n - t, m - t, d - n, m, 2, arrow), ui_line(c, d - n, m, d - n - t, m + t, 2, arrow);
}

// The left stick seen from a little above: its base, the cap and the cap's hollow top.
// Drawn low in a box as tall as the Wii's stick icons, so it lines up with the words beside it.
static void dark_stick(UiCanvas *c, int style) {
  const float y = 12;
  ui_fill_box(c, 2, y + 8, 60, 50, 25, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, 2, y + 6, 60, 50, 25, UI_RGBA(0x30, 0x30, 0x32, 0xff), UI_RGBA(0x04, 0x04, 0x04, 0xff));
  ui_fill_box(c, 8, y + 2, 48, 44, 22, RIM_TOP, UI_RGBA(0x10, 0x10, 0x10, 0xff));
  ui_fill_box(c, 13, y + 5, 38, 34, 17, FACE_TOP, FACE_BOTTOM);
  if (style == PAD_ICONS_PLAYSTATION || style == PAD_ICONS_PS4) label(c, 32, y + 22, 22, "L", UI_RGBA(0xc8, 0xc8, 0xcc, 0xff));
  else {  // The Xbox's has no letter, only a ring of grip around its top.
    ui_line_box(c, 17, y + 8.5f, 30, 27, 13.5f, 1.4f, UI_RGBA(0x5c, 0x5c, 0x60, 0xff));
    ui_line_box(c, 21, y + 12, 22, 20, 10, 1.2f, UI_RGBA(0x48, 0x48, 0x4c, 0xff));
  }
  ui_fill_box(c, 18, y + 6, 28, 8, 4, SHINE_TOP, SHINE_BOTTOM);
}

static void make(UiCanvas *c, int set, int number) {
  int broken = number >= BROKEN, button = number % BROKEN;
  int ps4 = set == PAD_ICONS_PS4, sony = ps4 || set == PAD_ICONS_PLAYSTATION, wii = set == PAD_ICONS_WII;
  const Plastic *plastic = &plastics[ps4 ? PLASTIC_PS4 : wii ? PLASTIC_WII : PLASTIC_PS5];
  if (button <= PAD_FACE_TOP) {
    sized(c, 64, 64);
    if (sony) plastic_box(c, plastic, 0.5f, 0.5f, 63, 63, 31.5f), sign(c, button, 32, 32, 13.5f, 5.2f, plastic->mark[button]);
    else if (wii) {
      if (button <= PAD_FACE_RIGHT) plastic = &plastics[PLASTIC_WII_HOLLOW];
      UiTextStyle letters = {.size = 40, .bold = 1, .color = plastic->ink, .align = UI_ALIGN_CENTER};
      plastic_box(c, plastic, 0.5f, 0.5f, 63, 63, 31.5f);
      ui_text(c, 32, 33, face_letters[1][button], &letters);
    } else dark_disc(c, 0, 0, 64), face_mark(c, (PadPhysical)button, set, 32, 31, 27);
    if (broken) cracks(c, 64, 64, 31);
    return;
  }
  switch (button) {
  case PAD_SHOULDER_L: case PAD_SHOULDER_R: case PAD_TRIGGER_L: case PAD_TRIGGER_R:
    sized(c, 80, 38);
    if (sony || wii) plastic_box(c, plastic, 0.5f, 0.5f, 79, 37, 12), words_within(c, 40, 19, 28, 62, shoulder_words(set, button), plastic->ink);
    else dark_pill(c, 80, 38, shoulder_words(set, button));
    if (broken) cracks(c, 80, 38, 11);
    return;
  case PAD_START: case PAD_SELECT:
    sized(c, 64, 64);
    if (sony) { plastic_small(c, plastic, button == PAD_START, ps4); return; }
    if (wii) plastic_box(c, plastic, 0.5f, 0.5f, 63, 63, 31.5f);
    else dark_disc(c, 0, 0, 64);
    if (wii || set == PAD_ICONS_SWITCH) {  // + and -.
      const uint32_t ink = wii ? plastic->ink : WHITE;
      const float y = wii ? 32 : 31;
      ui_line(c, 20, y, 44, y, 5, ink);
      if (button == PAD_START) ui_line(c, 32, y - 12, 32, y + 12, 5, ink);
    } else if (button == PAD_START) {  // Three lines, the menu button.
      for (int i = -1; i <= 1; i++) ui_line(c, 21, 31 + i * 7.5f, 43, 31 + i * 7.5f, 3.6f, WHITE);
    } else {  // Two windows one over the other, the view button.
      ui_line_box(c, 17, 18, 20, 16, 2.5f, 3, WHITE);
      ui_fill_box(c, 26, 27, 21, 17, 3, UI_RGBA(0x2a, 0x2a, 0x2c, 0xff), UI_RGBA(0x2a, 0x2a, 0x2c, 0xff));
      ui_line_box(c, 26, 27, 21, 17, 2.5f, 3, WHITE);
    }
    return;
  case PAD_DPAD:
    sized(c, 64, 64);
    if (sony) plastic_pad(c, plastic);
    else if (wii) wii_pad(c, plastic);
    else dark_pad(c);
    return;
  case PAD_STICK:
    sized(c, 64, 70);
    if (wii) wii_stick(c, plastic);
    else dark_stick(c, set);
    return;
  default: return;
  }
}

// A canvas's colours are multiplied by their alpha; a picture's are not.
static void keep_as_sprite(UiCanvas *c, Sprite *sprite) {
  for (int i = 0; c->pixels && i < c->width * c->height; i++) {
    uint8_t *p = c->pixels + (size_t)i * 4;
    for (int k = 0; k < 3; k++) p[k] = p[3] ? (uint8_t)(p[k] * 255 / p[3] > 255 ? 255 : p[k] * 255 / p[3]) : 0;
  }
  sprite->width = (uint32_t)c->width, sprite->height = (uint32_t)c->height, sprite->pixels = c->pixels;
}

static const Sprite *picture_for(int set, int number) {
  if (number < 0 || number >= PICTURES) return 0;
  pthread_mutex_lock(&made_lock);
  Sprite *sprite = &made[set][number];
  if (!sprite->pixels) {
    UiCanvas c = {0};
    make(&c, set, number);
    if (c.pixels) keep_as_sprite(&c, sprite);
  }
  pthread_mutex_unlock(&made_lock);
  return sprite->pixels ? sprite : 0;
}

// Keys, drawn as caps seen from above, light on their dark sides, with their name or, where a
// name would be too small to read, the sign keyboards have on them.
enum { CAP = 64 };
static void key_cap(UiCanvas *c, float x, float y, float w, float h) {
  ui_fill_box(c, x + 0.5f, y + 2, w - 1, h - 2.5f, 9, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, x + 1, y + 1, w - 2, h - 4, 8, UI_RGBA(0x9a, 0x9c, 0xa2, 0xff), UI_RGBA(0x16, 0x16, 0x18, 0xff));
  ui_fill_box(c, x + 3, y + 3, w - 6, h - 8, 7, UI_RGBA(0x40, 0x42, 0x46, 0xff), UI_RGBA(0x22, 0x22, 0x26, 0xff));
  float side = w * 0.1f, foot = h * 0.17f;
  ui_fill_box(c, x + side, y + 5, w - 2 * side, h - 5 - foot, 6, UI_RGBA(0x56, 0x58, 0x5e, 0xff), UI_RGBA(0x30, 0x32, 0x36, 0xff));
}

static void arrow_mark(UiCanvas *c, float cx, float cy, float size, int across, int down, float thick) {
  float tip_x = cx + (float)across * size, tip_y = cy + (float)down * size;
  ui_line(c, cx - (float)across * size, cy - (float)down * size, tip_x, tip_y, thick, WHITE);
  for (int side = -1; side <= 1; side += 2) {
    ui_line(c, tip_x, tip_y, tip_x - ((float)across + (float)(side * down)) * size * 0.75f, tip_y - ((float)down + (float)(side * across)) * size * 0.75f, thick, WHITE);
  }
}

static void draw_mouse(UiCanvas *c, int button) {
  sized(c, 48, CAP);
  ui_fill_box(c, 3, 3, 42, 60, 21, SHADOW_TOP, SHADOW_BOTTOM);
  ui_fill_box(c, 3, 1, 42, 60, 21, UI_RGBA(0xc4, 0xc6, 0xca, 0xff), UI_RGBA(0x30, 0x30, 0x34, 0xff));
  ui_fill_box(c, 6, 4, 36, 54, 18, UI_RGBA(0x46, 0x48, 0x4c, 0xff), UI_RGBA(0x20, 0x20, 0x24, 0xff));
  const uint32_t lit = UI_RGBA(0x5a, 0xe6, 0xf4, 0xff);
  if (button < 2) ui_fill_box(c, button ? 25.5f : 8, 6, 14.5f, 21, 8, lit, UI_RGBA(0x28, 0xa8, 0xbc, 0xff));
  ui_line(c, 7, 28.5f, 41, 28.5f, 2, UI_RGBA(0xc4, 0xc6, 0xca, 0xff));
  ui_line(c, 24, 5, 24, 28, 2, UI_RGBA(0xc4, 0xc6, 0xca, 0xff));
  ui_fill_box(c, 20.5f, 10, 7, 13, 3.5f, button == 2 ? lit : WHITE, button == 2 ? lit : UI_RGBA(0x90, 0x90, 0x94, 0xff));
  if (button > 2) label(c, 24, 44, 20, (const char[]){(char)('1' + button), 0}, WHITE);
}

// The keys that move, as they sit on a keyboard: one over three. `lit` has a bit for each lit,
// in the order of codes.
static void draw_four_keys(UiCanvas *c, const int codes[4], int lit) {
  sized(c, 92, CAP);
  static const float at[4][2] = {{30, 0}, {30, 31}, {0, 31}, {60, 31}};  // Up, down, left, right.
  static const int way[4][2] = {{0, -1}, {0, 1}, {-1, 0}, {1, 0}};
  for (int i = 0; i < 4; i++) {
    key_cap(c, at[i][0], at[i][1], 32, 33);
    if (lit >> i & 1) ui_fill_box(c, at[i][0] + 2, at[i][1] + 2, 28, 28, 6, UI_RGBA(0x5a, 0xe6, 0xf4, 0xff), UI_RGBA(0x18, 0x90, 0xa8, 0xff));
    char name[32];
    key_map_name(codes[i], 1, name, sizeof name);
    if (strlen(name) == 1 || (uint8_t)name[0] >= 0x80) label(c, at[i][0] + 16, at[i][1] + 14.5f, 21, name, WHITE);
    else arrow_mark(c, at[i][0] + 16, at[i][1] + 14.5f, 5.5f, way[i][0], way[i][1], 2.6f);
  }
}

static void draw_key(UiCanvas *c, int code) {
  char name[32];
  if (code < 0) { sized(c, CAP, CAP), key_cap(c, 0, 0, CAP, CAP), label(c, 32, 29, 40, "?", WHITE); return; }
  if (code >= KEY_MAP_MOUSE) { draw_mouse(c, code - KEY_MAP_MOUSE); return; }
  key_map_name(code, 1, name, sizeof name);
  static const struct { int code; char sign; const char *word; } marked[] = {
    {32, ' ', 0}, {257, 'e', 0}, {335, 'e', 0}, {259, 'b', 0}, {340, 's', 0}, {344, 's', 0}, {262, 'r', 0}, {263, 'l', 0}, {264, 'd', 0}, {265, 'u', 0},
    {341, 0, "Ctrl"}, {345, 0, "Ctrl"}, {342, 0, "Alt"}, {346, 0, "Alt"}, {280, 0, "Caps"}, {266, 0, "PgUp"}, {267, 0, "PgDn"}, {260, 0, "Ins"}, {281, 0, "ScrLk"}, {282, 0, "NumLk"}, {261, 0, "Del"},
  };  // GLFW's codes: space, Enter (two), Backspace, Shift (two), the arrows, and so on.
  char sign = 0;
  const char *word = name;
  for (size_t i = 0; i < sizeof marked / sizeof marked[0]; i++) if (marked[i].code == code) sign = marked[i].sign, word = marked[i].word ? marked[i].word : name;
  size_t length = strlen(word);
  int wide = sign == ' ' ? 104 : !sign && length > 2 && (uint8_t)word[0] < 0x80 ? 84 : CAP;
  sized(c, wide, CAP);
  key_cap(c, 0, 0, (float)wide, CAP);
  const float cx = (float)wide / 2, cy = 28;
  switch (sign) {
  case ' ':
    ui_line(c, cx - 24, cy - 2, cx - 24, cy + 7, 4.5f, WHITE), ui_line(c, cx - 24, cy + 7, cx + 24, cy + 7, 4.5f, WHITE), ui_line(c, cx + 24, cy + 7, cx + 24, cy - 2, 4.5f, WHITE);
    break;
  case 'e':  // Down and back to the left.
    ui_line(c, cx + 13, cy - 11, cx + 13, cy + 5, 4.5f, WHITE), ui_line(c, cx + 13, cy + 5, cx - 13, cy + 5, 4.5f, WHITE);
    ui_line(c, cx - 13, cy + 5, cx - 5, cy - 3, 4.5f, WHITE), ui_line(c, cx - 13, cy + 5, cx - 5, cy + 13, 4.5f, WHITE);
    break;
  case 'b': arrow_mark(c, cx, cy, 12, -1, 0, 4.5f); break;
  case 'r': arrow_mark(c, cx, cy, 12, 1, 0, 4.5f); break;
  case 'l': arrow_mark(c, cx, cy, 12, -1, 0, 4.5f); break;
  case 'd': arrow_mark(c, cx, cy, 12, 0, 1, 4.5f); break;
  case 'u': arrow_mark(c, cx, cy, 12, 0, -1, 4.5f); break;
  case 's': {  // A hollow arrow upwards.
    static const float edge[8][2] = {{0, -15}, {15, 1}, {7, 1}, {7, 13}, {-7, 13}, {-7, 1}, {-15, 1}, {0, -15}};
    for (int i = 0; i < 7; i++) ui_line(c, cx + edge[i][0], cy + edge[i][1], cx + edge[i + 1][0], cy + edge[i + 1][1], 3.8f, WHITE);
    break;
  }
  default: {
    words_within(c, cx, cy + 1, 40, (float)wide * 0.72f, word, WHITE);
  }
  }
}

// Each picture of the keys is kept, as drawing one takes a while: a key's by its code, and the
// four that move by theirs and which are lit, the oldest making room.
static const Sprite *move_keys(int place, int lit) {
  static const uint32_t ways[4] = {BUTTON_UP, BUTTON_DOWN, BUTTON_LEFT, BUTTON_RIGHT};
  static const KeyAction moves[4] = {ACTION_FORWARD, ACTION_BACK, ACTION_LEFT, ACTION_RIGHT};
  enum { KEPT = 2 * MOST_STICKS };
  static struct { int codes[4], lit; Sprite sprite; } kept[KEPT];
  static int next;
  int codes[4];
  for (int i = 0; i < 4; i++) {
    codes[i] = place == PAD_PS2_MENUS ? key_map_for_button(ways[i], place)
                                      : key_map_bound(place == PAD_PS2_WEREHOG || place == PAD_PS2_HINT_WEREHOG ? KEY_MAP_WEREHOG : KEY_MAP_SONIC, moves[i]);
  }
  for (int i = 0; i < KEPT; i++) if (kept[i].sprite.pixels && kept[i].lit == lit && !memcmp(kept[i].codes, codes, sizeof codes)) return &kept[i].sprite;
  int at = next;
  next = (next + 1) % KEPT;
  UiCanvas c = {.width = (int)kept[at].sprite.width, .height = (int)kept[at].sprite.height, .pixels = kept[at].sprite.pixels};
  memcpy(kept[at].codes, codes, sizeof codes);
  kept[at].lit = lit;
  draw_four_keys(&c, codes, lit);
  keep_as_sprite(&c, &kept[at].sprite);
  return kept[at].sprite.pixels ? &kept[at].sprite : 0;
}

// A key's picture. On the game's thread alone.
static const Sprite *key_code_picture(int code) {
  static Sprite kept[KEY_MAP_CODES + 1];  // The last is for a button no key does.
  Sprite *sprite = &kept[code >= 0 && code < KEY_MAP_CODES ? code : KEY_MAP_CODES];
  if (!sprite->pixels) {
    UiCanvas c = {0};
    draw_key(&c, code);
    keep_as_sprite(&c, sprite);
  }
  return sprite->pixels ? sprite : 0;
}

// The key that does what a Classic Controller's button does now.
static const Sprite *key_picture(int classic, int place) {
  static const uint32_t buttons[] = {[CLASSIC_A] = BUTTON_A, [CLASSIC_B] = BUTTON_B, [CLASSIC_X] = BUTTON_ONE, [CLASSIC_Y] = BUTTON_TWO, [CLASSIC_L] = BUTTON_CLASSIC_L,
                                     [CLASSIC_R] = BUTTON_CLASSIC_R, [CLASSIC_ZL] = BUTTON_CLASSIC_ZL, [CLASSIC_ZR] = BUTTON_CLASSIC_ZR, [CLASSIC_PLUS] = BUTTON_PLUS,
                                     [CLASSIC_MINUS] = BUTTON_MINUS, [CLASSIC_DASH] = BUTTON_WEREHOG_DASH, [CLASSIC_HOLD] = BUTTON_CLASSIC_R};
  if (classic == CLASSIC_PAD || classic == CLASSIC_STICK) return move_keys(place, 0);
  return key_code_picture(key_map_for_button(buttons[classic], place));
}

static float put_button(UiCanvas *canvas, int button, int place, float x, float y, float height) {
  int style = pad_icons_style_now();
  const Sprite *sprite = style == PAD_ICONS_KEYBOARD ? key_picture(button, place) : picture_for(pad_icons_set(style), (int)physical_for(button, place));
  if (!sprite || !sprite->height) return 0;
  // A shoulder button is as wide as others are high, near enough, so it isn't as high.
  float wide = (float)sprite->width / (float)sprite->height, high = wide > 1.8f ? height * 0.78f : height;
  ui_picture(canvas, sprite->pixels, (int)sprite->width, (int)sprite->height, x, y - high / 2, high * wide, high);
  return high * wide;
}
float pad_icons_draw(UiCanvas *canvas, int what, float x, float y, float height) {
  static const int classic[] = {[PAD_MENU_ACCEPT] = CLASSIC_A, [PAD_MENU_BACK] = CLASSIC_B, [PAD_MENU_PREVIOUS] = CLASSIC_L, [PAD_MENU_NEXT] = CLASSIC_R, [PAD_MENU_OTHER] = CLASSIC_Y};
  return put_button(canvas, classic[what], PAD_PS2_MENUS, x, y, height);
}
float pad_icons_draw_top(UiCanvas *canvas, float x, float y, float height) { return put_button(canvas, CLASSIC_A, PAD_PS2_SONIC, x, y, height); }

// The pictures to paint in the image being dressed, and where, in its own pixels.
enum { MOST_JOBS = 32 };
static struct { const Sprite *sprite; int left, top, w, h; int all, from, lower; } jobs[MOST_JOBS];  // `all`: how wide the whole picture is when this is only a piece of it, from `from`, and how much `lower` it goes. In quarters.
static int job_count;

static void paint(const Sprite *sprite, int left, int top, int w, int h) {
  if (!sprite || w <= 0 || h <= 0 || job_count == MOST_JOBS) return;
  jobs[job_count].all = jobs[job_count].from = jobs[job_count].lower = 0;
  jobs[job_count].sprite = sprite, jobs[job_count].left = left, jobs[job_count].top = top, jobs[job_count].w = w, jobs[job_count++].h = h;
}

// The image made larger, without what is under the pictures, and the pictures painted in it.
// Smaller levels follow, each half the size, down to the Wii's own.
static int enlarge(uint32_t address, uint8_t **rgba, uint32_t *width, uint32_t *height) {
  static uint8_t *large;
  static size_t large_size;
  uint32_t w = *width, h = *height;
  // Four times is as sharp as 1440p for what is shown at the Wii's size; the small images,
  // the quick-time events' among them, are shown larger.
  uint32_t k = w > 128 || h > 128 ? 4 : 8, levels = k == 4 ? 3 : 4;
  size_t size = 0;
  for (uint32_t level = 0; level < levels; level++) size += (size_t)(w * k >> level) * (h * k >> level) * 4;
  if (size > large_size) {
    uint8_t *more = realloc(large, size);
    if (!more) return 0;
    large = more, large_size = size;
  }
  for (int i = 0; i < job_count; i++)
    for (int y = jobs[i].top; y < jobs[i].top + jobs[i].h; y++) memset(*rgba + ((size_t)y * w + jobs[i].left) * 4, 0, (size_t)jobs[i].w * 4);
  // As the graphics chip blends a pixel with the ones beside it, k points to each.
  const int whole = 2 * (int)k;
  const int sharp = sharp_letters_enlarge(address, *rgba, w, h, k, large) || sharp_menus_enlarge(address, *rgba, w, h, k, large);
  for (uint32_t y = 0; y < h * k && !sharp; y++) {
    int v = 2 * (int)y + 1 - (int)k, v0 = v < 0 ? 0 : v / whole, fv = v < 0 ? 0 : v % whole, v1 = v0 + 1 < (int)h ? v0 + 1 : v0;
    const uint8_t *upper = *rgba + (size_t)v0 * w * 4, *under = *rgba + (size_t)v1 * w * 4;
    uint8_t *to = large + (size_t)y * w * k * 4;
    for (uint32_t x = 0; x < w * k; x++, to += 4) {
      int u = 2 * (int)x + 1 - (int)k, u0 = u < 0 ? 0 : u / whole, fu = u < 0 ? 0 : u % whole, u1 = u0 + 1 < (int)w ? u0 + 1 : u0;
      for (int c = 0; c < 4; c++) {
        int a = upper[u0 * 4 + c] * (whole - fu) + upper[u1 * 4 + c] * fu, b = under[u0 * 4 + c] * (whole - fu) + under[u1 * 4 + c] * fu;
        to[c] = (uint8_t)((a * (whole - fv) + b * fv + whole * whole / 2) / (whole * whole));
      }
    }
  }
  for (int i = 0; i < job_count; i++) {
    int n = (int)k, across = jobs[i].w * n, down = jobs[i].h * n, all = jobs[i].all * n / 4, from = jobs[i].from * n / 4;
    uint8_t *whole_picture = all ? calloc((size_t)all * (size_t)down, 4) : 0;
    if (!whole_picture) {
      put_sprite(jobs[i].sprite, large, w * k, jobs[i].left * n, jobs[i].top * n, across, down);
      continue;
    }
    put_sprite(jobs[i].sprite, whole_picture, (uint32_t)all, 0, 0, all, down);
    int middle = OVERLAP * n / 8 - n / 2, first = from ? from + middle : 0, end = from ? all : across - middle;
    for (int y = 0; y < down; y++) {
      for (int x = 0; x < all; x++) if (x < first || x >= end) whole_picture[((size_t)y * (size_t)all + (size_t)x) * 4 + 3] = 0;  // Its colour stays, for the edge to blend with.
      memcpy(large + ((size_t)(jobs[i].top * n + jobs[i].lower * n / 4 + y) * w * k + (size_t)(jobs[i].left * n)) * 4, whole_picture + ((size_t)y * (size_t)all + (size_t)from) * 4, (size_t)across * 4);
    }
    free(whole_picture);
  }
  const uint8_t *from = large;
  for (uint32_t level = 1; level < levels; level++) {
    uint32_t from_w = w * k >> (level - 1), to_w = from_w / 2, to_h = h * k >> level;
    uint8_t *to = (uint8_t *)from + (size_t)from_w * to_h * 2 * 4;
    for (uint32_t y = 0; y < to_h; y++) {
      for (uint32_t x = 0; x < to_w; x++) {
        const uint8_t *p = from + ((size_t)y * 2 * from_w + x * 2) * 4, *four[4] = {p, p + 4, p + from_w * 4, p + from_w * 4 + 4};
        uint8_t *out = to + ((size_t)y * to_w + x) * 4;
        int alpha = four[0][3] + four[1][3] + four[2][3] + four[3][3];
        for (int c = 0; c < 3; c++) {
          int sum = 0, plain = 0;
          for (int n = 0; n < 4; n++) sum += four[n][c] * four[n][3], plain += four[n][c];
          out[c] = (uint8_t)(alpha ? (sum + alpha / 2) / alpha : plain / 4);
        }
        out[3] = (uint8_t)((alpha + 2) / 4);
      }
    }
    from = to;
  }
  *rgba = large, *width = w * k, *height = h * k;
  return (int)levels;
}

// An ellipse given by its middle and two half axes at right angles in space, as a disc seen at
// an angle: in the canvas's units.
static void disc_seen(UiCanvas *c, UiPoint middle, UiPoint u, UiPoint v, uint32_t top, uint32_t bottom) {
  const float k = c->scale, det = u.x * v.y - u.y * v.x, reach_x = hypotf(u.x, v.x), reach_y = hypotf(u.y, v.y);
  if (fabsf(det) < 1e-4f || !c->pixels) return;
  for (int y = (int)((middle.y - reach_y) * k) - 1; y <= (int)((middle.y + reach_y) * k) + 1; y++) {
    if (y < 0 || y >= c->height) continue;
    float dy = ((float)y + 0.5f) / k - middle.y, share = fminf(fmaxf((dy / reach_y + 1) / 2, 0), 1);
    for (int x = (int)((middle.x - reach_x) * k) - 1; x <= (int)((middle.x + reach_x) * k) + 1; x++) {
      if (x < 0 || x >= c->width) continue;
      float dx = ((float)x + 0.5f) / k - middle.x, a = (dx * v.y - dy * v.x) / det, b = (dy * u.x - dx * u.y) / det, far = hypotf(a, b);
      float cover = 1;
      if (far > 1e-3f) {
        float slope = hypotf(a * v.y - b * u.y, b * u.x - a * v.x) / (fabsf(det) * far);
        cover = fminf(fmaxf((1 - far) / slope * k + 0.5f, 0), 1);
      }
      uint8_t *p = c->pixels + ((size_t)y * (size_t)c->width + (size_t)x) * 4;
      for (int n = 0; n < 4; n++) {
        float from = (float)(top >> (24 - 8 * n) & 255), to = (float)(bottom >> (24 - 8 * n) & 255), colour = from + (to - from) * share;
        p[n] = (uint8_t)(colour * cover + p[n] * (1 - cover) + 0.5f);
      }
    }
  }
}

// A stick seen from above and in front, leaning. Everything on it is a disc along its stem.
typedef struct { uint32_t edge[2], well[2], stem[2], side[2], rim[2], face[2], grip; } StickColours;
static void leaning_stick(UiCanvas *c, int set, float foot, float bottom, float size, int ways) {
  static const StickColours dark = {
    {UI_RGBA(0xd4, 0xd6, 0xdc, 0xff), UI_RGBA(0x80, 0x82, 0x89, 0xff)}, {UI_RGBA(0x0a, 0x0a, 0x0b, 0xff), UI_RGBA(0x2e, 0x2e, 0x31, 0xff)},
    {UI_RGBA(0x18, 0x18, 0x1a, 0xff), UI_RGBA(0x3a, 0x3a, 0x3e, 0xff)}, {UI_RGBA(0x6c, 0x6d, 0x73, 0xff), UI_RGBA(0x20, 0x20, 0x23, 0xff)},
    {UI_RGBA(0xe0, 0xe2, 0xe8, 0xff), UI_RGBA(0x8e, 0x90, 0x98, 0xff)}, {UI_RGBA(0x1a, 0x1a, 0x1c, 0xff), UI_RGBA(0x42, 0x42, 0x46, 0xff)}, UI_RGBA(0x72, 0x73, 0x79, 0xff)};
  static const StickColours white = {
    {UI_RGBA(0x78, 0x80, 0x8c, 0xff), UI_RGBA(0x5a, 0x62, 0x6e, 0xff)}, {UI_RGBA(0x9c, 0xa4, 0xb0, 0xff), UI_RGBA(0xe2, 0xe6, 0xec, 0xff)},
    {UI_RGBA(0x50, 0x56, 0x60, 0xff), UI_RGBA(0x9a, 0xa1, 0xac, 0xff)}, {UI_RGBA(0xe8, 0xeb, 0xf0, 0xff), UI_RGBA(0x90, 0x98, 0xa4, 0xff)},
    {UI_RGBA(0xff, 0xff, 0xff, 0xff), UI_RGBA(0xe0, 0xe4, 0xea, 0xff)}, {UI_RGBA(0xf0, 0xf2, 0xf6, 0xff), UI_RGBA(0xff, 0xff, 0xff, 0xff)}, UI_RGBA(0x9a, 0xa3, 0xb0, 0xff)};
  const StickColours *is = set == PAD_ICONS_WII ? &white : &dark;
  int sony = set == PAD_ICONS_PLAYSTATION || set == PAD_ICONS_PS4;
  const float SEEN = 0.70f;  // How high the eye is, in radians.
  float across = (float)(!!(ways & RIGHT) - !!(ways & LEFT)), away = (float)(!!(ways & UP) - !!(ways & DOWN)), much = hypotf(across, away);
  float lean = much > 0 ? ways & SLIGHTLY ? 0.24f : 0.50f : 0;
  if (much > 0) across /= much, away /= much;
  // The stem's way, and two at right angles to it: across what it leans to, and along it.
  float to_x = much > 0 ? across : 0, to_z = much > 0 ? away : 1, up = cosf(lean), out = sinf(lean);
  // A place in space (x across, y up, z away), on the canvas.
#define ON(x, y, z) ((UiPoint){size * (x), -size * ((y) * cosf(SEEN) + (z) * sinf(SEEN))})
  const UiPoint stem = ON(out * to_x, up, out * to_z), u = ON(to_z, 0, -to_x), v = ON(up * to_x, -out, up * to_z), flat_u = ON(1, 0, 0), flat_v = ON(0, 0, 1);
#undef ON
  const float RADIUS = 16.6f;
  const UiPoint base = {foot, bottom - size * (RADIUS * sinf(SEEN) + 0.6f)};
#define TIMES(p, by) ((UiPoint){(p).x * (by), (p).y * (by)})
#define FLAT(radius, colours) disc_seen(c, base, TIMES(flat_u, radius), TIMES(flat_v, radius), (colours)[0], (colours)[1])
#define DISC(radius, high, colours) disc_seen(c, (UiPoint){base.x + stem.x * (high), base.y + stem.y * (high)}, TIMES(u, radius), TIMES(v, radius), (colours)[0], (colours)[1])
  FLAT(RADIUS, is->edge);
  FLAT(RADIUS - 1.7f, is->well);
  for (float high = 0; high < 12; high += 0.25f) DISC(7.5f - high * 0.12f, high, is->stem);
  for (float high = 11.5f; high < 15; high += 0.125f) DISC(high < 12.5f ? 12.2f + high - 11.5f : 13.2f, high, is->side);
  DISC(13.2f, 15, is->rim);
  DISC(11.6f, 15, is->face);
  if (sony) {
    const UiPoint top = {base.x + stem.x * 15, base.y + stem.y * 15};
    label(c, top.x, top.y, fminf(fabsf(v.y) + fabsf(u.y), size) * 14.5f, "L", UI_RGBA(0xe4, 0xe4, 0xe8, 0xff));
  } else {
    const uint32_t grip[2] = {is->grip, is->grip};
    DISC(9.4f, 15, grip);
    DISC(8.5f, 15, is->face);
  }
#undef DISC
#undef FLAT
#undef TIMES
}

// The arrows, in the game's own places: `w` and `h` of a canvas two units to each of its pixels.
static void red_arrow(UiCanvas *c, int kind) {
  const uint32_t RED = UI_RGBA(0xe0, 0x06, 0x06, 0xff);
#define SHAPE(...) do { const UiPoint at[] = {__VA_ARGS__}; ui_fill_shape(c, at, sizeof at / sizeof *at, 0.8f, RED, RED); } while (0)
  switch (kind) {
  case ARROW_SIDES:  // An arch with a head at each foot.
    for (int i = 0; i < 48; i++) {
      float a = ((float)i / 48 - 0.5f) * 1.9f, b = ((float)(i + 1) / 48 - 0.5f) * 1.9f, middle = fabsf(a + b) / 1.9f;
      ui_line(c, 57 + 52 * sinf(a), 24 - 20 * cosf(a), 57 + 52 * sinf(b), 24 - 20 * cosf(b), 2.6f + 3.2f * middle, RED);
    }
    SHAPE({3, 25}, {18.5f, 4}, {19, 14}, {27, 21.5f});
    SHAPE({111, 25}, {95.5f, 4}, {95, 14}, {87, 21.5f});
    break;
  case ARROW_AROUND: {  // A ring lying flat, open in front, thicker the nearer it is.
    const float first = 2.02f, last = 6.283185f + 1.05f;  // From the left of the gap round the back to its right.
    for (int i = 0; i < 72; i++) {
      float a = first + (last - first) * (float)i / 72, b = first + (last - first) * (float)(i + 1) / 72, near = (sinf((a + b) / 2) + 1) / 2;
      ui_line(c, 52 + 44 * cosf(a), 21 + 17 * sinf(a), 52 + 44 * cosf(b), 21 + 17 * sinf(b), 2.4f + 6.2f * near, RED);
    }
    SHAPE({52, 37.5f}, {74, 24}, {72, 34.5f}, {76, 49.5f});
    break;
  }
  case ARROW_UP: SHAPE({17, 2}, {31, 15}, {25, 14}, {25.5f, 47}, {8.5f, 47}, {9, 14}, {3, 15}); break;
  case ARROW_DOWN: SHAPE({37, 57}, {71, 37}, {48.5f, 35}, {46, 3}, {28, 3}, {25.5f, 35}, {3, 37}); break;
  case ARROW_HEAD: SHAPE({1, 1}, {26, 9}, {51, 1}, {26, 45}); break;
  default: break;
  }
#undef SHAPE
}

enum { SHEETS = sizeof leaning / sizeof *leaning };
static void dress_sticks(const Sticks *s, uint32_t address) {
  static Sprite sticks[PAD_ICONS_SETS][SHEETS][MOST_STICKS], arrows[SHEETS][MOST_ARROWS];  // Kept: drawn once each.
  remember(address, s->name, 0);
  int set = pad_icons_set_now(), keys = pad_icons_style_now() == PAD_ICONS_KEYBOARD, sheet = (int)(s - leaning);
  for (int i = 0; i < MOST_STICKS && s->sticks[i].right; i++) {
    int left = s->sticks[i].left, top = s->sticks[i].top, wide = s->sticks[i].right - left + 1, high = s->sticks[i].bottom - top + 1, ways = s->sticks[i].ways;
    Sprite *sprite = &sticks[set][sheet][i];
    if (!keys && !sprite->pixels) {
      UiCanvas c = {0};
      sized(&c, wide * 2, high * 2);
      leaning_stick(&c, set, s->sticks[i].foot, (float)high * 2, high > 40 ? 3.0f : 1.8f, ways);
      keep_as_sprite(&c, sprite);
    }
    paint(keys ? move_keys(pad_ps2_place(), ways & (SLIGHTLY - 1)) : sprite->pixels ? sprite : 0, left, top, wide, high);
  }
  for (int i = 0; i < MOST_ARROWS && s->arrows[i].kind; i++) {
    int left = s->arrows[i].left, top = s->arrows[i].top, wide = s->arrows[i].right - left + 1, high = s->arrows[i].bottom - top + 1;
    Sprite *sprite = &arrows[sheet][i];
    if (!sprite->pixels) {
      UiCanvas c = {0};
      sized(&c, wide * 2, high * 2);
      red_arrow(&c, s->arrows[i].kind);
      keep_as_sprite(&c, sprite);
    }
    // Over the keys it would cover the one to press, which is lit already.
    static uint8_t clear[4];
    static const Sprite nothing = {.pixels = clear, .width = 1, .height = 1};
    paint(keys && s->arrows[i].kind == ARROW_HEAD ? &nothing : sprite->pixels ? sprite : 0, left, top, wide, high);
  }
}

// The Werehog's sign for poles and doors is a wide button, with a glow of its shape in the lower
// half of the image. One as wide as it is high takes a taller place, and a round glow.
enum { HOLD_SIZE = 42, HOLD_GLOW_TOP = 64, HOLD_GLOW_MIDDLE = 32 };
static void dress_hold(const Sprite *sprite, int middle, int row) {
  static Sprite glow;
  if (!glow.pixels) {
    UiCanvas c = {0};
    sized(&c, 128, 64);
    ui_fill_box(&c, -2, -2, 132, 68, 0, UI_RGBA(0, 0, 0, 0xff), UI_RGBA(0, 0, 0, 0xff));
    for (int i = 0; i <= 40; i++) {  // From its faint edge to the full light.
      float part = (float)i / 40, radius = 31.5f - 13 * part;
      int light = (int)(255 * part * part);
      disc_seen(&c, (UiPoint){64, HOLD_GLOW_MIDDLE}, (UiPoint){radius, 0}, (UiPoint){0, radius}, UI_RGBA(light, light, light, 0xff), UI_RGBA(light, light, light, 0xff));
    }
    keep_as_sprite(&c, &glow);
  }
  int top = row - HOLD_SIZE / 2;
  paint(sprite, middle - HOLD_SIZE / 2, top > 0 ? top : 0, HOLD_SIZE, HOLD_SIZE);
  paint(glow.pixels ? &glow : 0, 0, HOLD_GLOW_TOP, 128, 64);
}

// Paints a picture over two letters that are shown together, or over one.
static void paint_halves(const Sprite *sprite, const Half half[2]) {
  if (!half[1].wide) {
    paint(sprite, half[0].left, half[0].top, half[0].wide, half[0].high);
    return;
  }
  for (int i = 0; i < 2; i++) {
    int job = job_count;
    paint(sprite, half[i].left, half[i].top, half[i].wide, half[i].high < half[!i].high ? half[i].high : half[!i].high);
    if (job_count > job) jobs[job].all = (half[0].wide + half[1].wide) * 4 - OVERLAP, jobs[job].from = i ? half[0].wide * 4 - OVERLAP : 0, jobs[job].lower = half[i].lower;
  }
}

static void dress_letters(size_t sheet, uint32_t address) {
  remember(address, "Chip's advice", 0);
  int style = pad_icons_style_now(), place = pad_ps2_place();
  // He speaks of play, whether or not the game stops to listen.
  int werehog = place == PAD_PS2_WEREHOG || place == PAD_PS2_HINT_WEREHOG;
  place = werehog ? PAD_PS2_WEREHOG : PAD_PS2_SONIC;
  // What each PlayStation 2 button does is on these in the Classic Controller's version.
  const int classic[SIGNS] = {[SIGN_CROSS] = CLASSIC_B, [SIGN_SQUARE] = CLASSIC_Y, [SIGN_CIRCLE] = CLASSIC_X, [SIGN_TRIANGLE] = CLASSIC_A};
  // A sheet with Circle alone is the advice on lines of rings (stage 51), which with the
  // modern boost isn't the boost's button any more.
  int only_circle = letters[sheet].sign[SIGN_CIRCLE].left >= 0 && letters[sheet].sign[SIGN_CROSS].left < 0 &&
                    letters[sheet].sign[SIGN_SQUARE].left < 0 && letters[sheet].sign[SIGN_TRIANGLE].left < 0;
  int rings = only_circle && !werehog && pad_ps2_modern();
  for (int s = 0; s < SIGNS; s++) {
    int left = letters[sheet].sign[s].left, top = letters[sheet].sign[s].top;
    if (left < 0) continue;
    int button = rings ? CLASSIC_A : classic[s];
    paint(style == PAD_ICONS_KEYBOARD ? key_picture(button, place) : picture_for(pad_icons_set_now(), (int)physical_for(button, place)),
          left, top, SIGN_WIDE, SIGN_HIGH);
  }
  int modern = pad_ps2_werehog_modern();
  for (size_t d = 0; modern && d < sizeof dash_letters / sizeof *dash_letters; d++) {
    if (dash_letters[d].bytes_hash == letters[sheet].bytes_hash)
      paint_halves(style == PAD_ICONS_KEYBOARD ? key_picture(CLASSIC_DASH, place) : picture_for(pad_icons_set_now(), PAD_TRIGGER_R), dash_letters[d].half);
  }
  for (size_t d = 0; d < sizeof shoulder_letters / sizeof *shoulder_letters; d++) {
    if (shoulder_letters[d].bytes_hash != letters[sheet].bytes_hash) continue;
    for (int b = 0; b < 2; b++) {
      int button = b ? CLASSIC_R : CLASSIC_L;
      const Half other[2] = {shoulder_letters[d].modern};
      paint_halves(style == PAD_ICONS_KEYBOARD ? key_picture(button, place) : picture_for(pad_icons_set_now(), (int)physical_for(button, place)),
                   b && modern && other[0].wide ? other : shoulder_letters[d].half[b]);
    }
  }
}

static void dress_words(size_t sheet, uint32_t address) {
  static const int classic[WORD_BUTTONS] = {[WORD_X] = CLASSIC_X, [WORD_Y] = CLASSIC_Y, [WORD_A] = CLASSIC_A, [WORD_R] = CLASSIC_R};
  remember(address, "the Werehog's cards", 0);
  for (int b = 0; b < WORD_BUTTONS; b++) {
    const Sprite *sprite = pad_icons_style_now() == PAD_ICONS_KEYBOARD ? key_picture(classic[b], PAD_PS2_WEREHOG)
                                                                       : picture_for(pad_icons_set_now(), (int)physical_for(classic[b], PAD_PS2_WEREHOG));
    paint(sprite, word_sheets[sheet].sign[b].left, word_sheets[sheet].sign[b].top, word_sheets[sheet].sign[b].wide, word_sheets[sheet].sign[b].high);
  }
}

// The left stick with its letter, between arrows to the sides it is moved to.
static const Sprite *stick_piece(int piece) {
  static Sprite sprites[3];
  if (!sprites[piece].pixels) {
    UiCanvas c = {0};
    sized(&c, CAP, CAP);
    if (piece == 1) dark_disc(&c, 0, 0, CAP), label(&c, 32, 31, 44, "L", WHITE);
    else arrow_mark(&c, 32, 32, 16, piece - 1, 0, 7);
    keep_as_sprite(&c, &sprites[piece]);
  }
  return sprites[piece].pixels ? &sprites[piece] : 0;
}

static void dress_colossus(size_t sheet, uint32_t address) {
  static const int classic[COLOSSUS_STICK] = {CLASSIC_X, CLASSIC_Y, CLASSIC_A};
  static uint8_t clear[4];
  static const Sprite nothing = {.width = 1, .height = 1, .pixels = clear};
  remember(address, "the Gaia Colossus' cards", 0);
  static const KeyAction dodges[3] = {ACTION_LEFT, ACTION_BACK, ACTION_RIGHT};
  const int keys = pad_icons_style_now() == PAD_ICONS_KEYBOARD;
  for (int b = 0; b < COLOSSUS_SIGNS; b++) {
    const Sprite *sprite = b == COLOSSUS_BLANK ? &nothing : b >= COLOSSUS_STICK ? (keys ? key_code_picture(key_map_bound(KEY_MAP_SONIC, dodges[b - COLOSSUS_STICK])) : stick_piece(b - COLOSSUS_STICK))
                         : keys ? key_picture(classic[b], PAD_PS2_SONIC) : picture_for(pad_icons_set_now(), (int)physical_for(classic[b], PAD_PS2_SONIC));
    paint(sprite, colossus_sheets[sheet].sign[b].left, colossus_sheets[sheet].sign[b].top, colossus_sheets[sheet].sign[b].wide, colossus_sheets[sheet].sign[b].high);
  }
}

static void dress_known(const Known *k, uint32_t address, uint32_t width, const uint8_t *rgba) {
  // The buttons: in each band, runs of columns with something in them, two clear columns
  // apart at least.
  int runs[MOST_BUTTONS][4], count = 0;
  uint32_t band_height = (k->bottom - k->top) / k->bands;
  for (int band = 0; band < k->bands; band++) {
    uint32_t top = k->top + band * band_height, bottom = top + band_height;
    int start = -1, gap = 0, found = 0;
    for (int cell = 0; k->grid && cell < k->buttons; cell++) {
      uint32_t cell_width = (k->right - k->left) / k->buttons;
      if (count < MOST_BUTTONS)
        runs[count][0] = (int)(k->left + cell * cell_width), runs[count][1] = (int)(k->left + (cell + 1) * cell_width) - 1,
        runs[count][2] = (int)top, runs[count][3] = (int)bottom;
      count++, found++;
    }
    for (uint32_t x = k->left; !k->grid && x <= k->right; x++) {
      int used = 0;
      for (uint32_t y = top; x < k->right && y < bottom && !used; y++) used = rgba[(y * width + x) * 4 + 3] > 24;
      if (used) {
        if (start < 0) start = (int)x;
        gap = 0;
      } else if (start >= 0 && (++gap >= 2 || x == k->right)) {
        if (count < MOST_BUTTONS) runs[count][0] = start, runs[count][1] = (int)x - gap, runs[count][2] = (int)top, runs[count][3] = (int)bottom;
        count++, found++;
        start = -1;
      }
    }
    if (found != k->buttons) count = -1000;
  }
  if (count != k->bands * k->buttons) {
    fprintf(stderr, "pad icons: %s doesn't hold the buttons expected: left as it is\n", k->name);
    return;
  }
  remember(address, k->name, k->quick);
  int style = pad_icons_style_now(), place = pad_ps2_place();
  for (int b = 0; b < count; b++) {
    int classic = k->classic[b];
    if (classic == CLASSIC_KEEP) continue;
    int left = runs[b][0], right = runs[b][1], top = runs[b][3], bottom = -1;
    for (int y = runs[b][2]; y < runs[b][3]; y++) {
      for (int x = left; x <= right; x++) {
        if (rgba[(y * width + x) * 4 + 3] > 24) { top = y < top ? y : top; bottom = y > bottom ? y : bottom; }
      }
    }
    PadPhysical button = physical_for(classic, place);
    // The quick-time events' own, whole or broken, may be the PlayStation 2 version's.
    static const PadPhysical quick_ps2[] = {[CLASSIC_A] = PAD_FACE_RIGHT, [CLASSIC_B] = PAD_FACE_BOTTOM, [CLASSIC_X] = PAD_FACE_TOP, [CLASSIC_Y] = PAD_FACE_LEFT};
    if ((k->quick || k->grid == GRID_BROKEN) && classic <= CLASSIC_Y && pad_ps2_quick_ps2()) button = quick_ps2[classic];
    // A broken button fills its whole quarter, shards and all; a whole one its own bounds.
    int broken = k->grid == GRID_BROKEN;
    const Sprite *sprite = style == PAD_ICONS_KEYBOARD ? key_picture(classic, place) : picture_for(pad_icons_set_now(), (int)button + (broken ? BROKEN : 0));
    if (broken) paint(sprite, runs[b][0], runs[b][2], runs[b][1] - runs[b][0] + 1, runs[b][3] - runs[b][2]);
    else if (classic == CLASSIC_HOLD && sprite && sprite->width < sprite->height * 3 / 2) {
      for (int y = top; y <= bottom; y++) memset((uint8_t *)rgba + ((size_t)y * width + (size_t)left) * 4, 0, (size_t)(right - left + 1) * 4);
      dress_hold(sprite, (left + right + 1) / 2, (top + bottom + 1) / 2);
    } else paint(sprite, left, top, right - left + 1, bottom - top + 1);
  }
}

// The footer's sheet in each language, whose third row on the left, "OK", no line of the game
// uses. There goes the word for the options, which the world map's line has (options_menu.c).
static const struct { uint64_t bytes_hash; const char *word; int japanese; } option_words[] = {
  {0xa72a2ce08179f767ull, "オプション", 1}, {0xffc95b778114f9eaull, "Options"}, {0x4ecd68cb7192f2abull, "Options"},
  {0x4271f0fb722b7994ull, "Optionen"}, {0x1a93f40541157d86ull, "Opzioni"}, {0x1d291048388917c9ull, "Opciones"},
};
enum { OPTION_WORDS = sizeof option_words / sizeof option_words[0], WORD_LEFT = 33, WORD_TOP = 64, WORD_WIDE = 85, WORD_HIGH = 32 };

static void dress_option_word(uint64_t hash) {
  static Sprite word[OPTION_WORDS];
  for (int i = 0; i < OPTION_WORDS; i++) {
    if (option_words[i].bytes_hash != hash) continue;
    if (!word[i].pixels) {
      UiCanvas c = {0};
      sized(&c, WORD_WIDE, WORD_HIGH);
      UiTextStyle style = {.size = option_words[i].japanese ? 16 : 17.5f, .plain = 1, .color = UI_RGBA(0xff, 0xff, 0xff, 0xff), .align = UI_ALIGN_LEFT,
                           .outline = UI_RGBA(0xff, 0xff, 0xff, 0xff), .outline_width = 0.2f, .japanese = option_words[i].japanese};
      ui_text(&c, 1.5f, 18.2f, option_words[i].word, &style);
      keep_as_sprite(&c, &word[i]);
    }
    paint(word[i].pixels ? &word[i] : 0, WORD_LEFT, WORD_TOP, WORD_WIDE, WORD_HIGH);
  }
}

int pad_icons_dress(uint32_t address, int format, const uint8_t *source, uint32_t bytes, uint8_t **picture, uint32_t *wide, uint32_t *high) {
  if (!pad_ps2_wanted()) return 0;
  const uint32_t width = *wide, height = *high;
  const uint8_t *rgba = *picture;
  job_count = 0;
  static int scan = -1;
  if (scan < 0) scan = getenv("WII_RECOMP_ICON_SCAN") != 0;
  if (scan && width <= 256 && height <= 256) {
    // Every small image once, to find the ones with buttons in them.
    static uint64_t seen[4096];
    static int seen_count;
    uint64_t hash = fnv(source, bytes);
    int old = 0;
    for (int i = 0; i < seen_count && !old; i++) old = seen[i] == hash;
    if (!old && seen_count < 4096) {
      seen[seen_count++] = hash;
      fprintf(stderr, "pad icons: image format %d %ux%u at %08x hash 0x%016llxull\n", format, width, height, address, (unsigned long long)hash);
      const char *folder = getenv("WII_RECOMP_ICON_SCAN");
      char path[512];
      snprintf(path, sizeof path, "%s/%016llx_%ux%u.rgba", folder, (unsigned long long)hash, width, height);
      FILE *file = fopen(path, "wb");
      if (file) { fwrite(rgba, 4, (size_t)width * height, file); fclose(file); }
    }
  }
  uint64_t hash = 0;
  int found = 0;
  for (int i = 0; i < KNOWN; i++) {
    if (known[i].width != width || known[i].height != height) continue;
    if (!hash) hash = fnv(source, bytes);
    for (int h = 0; h < MOST_HASHES && known[i].bytes_hash[h]; h++) if (known[i].bytes_hash[h] == hash) found = 1, dress_known(&known[i], address, width, rgba);
  }
  for (size_t i = 0; i < sizeof leaning / sizeof leaning[0]; i++) {
    if (leaning[i].width != width || leaning[i].height != height) continue;
    if (!hash) hash = fnv(source, bytes);
    if (leaning[i].bytes_hash == hash) found = 1, dress_sticks(&leaning[i], address);
  }
  for (size_t i = 0; i < sizeof letters / sizeof letters[0] && width == LETTERS_WIDE && height == LETTERS_WIDE; i++) {
    if (!hash) hash = fnv(source, bytes);
    if (letters[i].bytes_hash == hash) found = 1, dress_letters(i, address);
  }
  for (size_t i = 0; i < sizeof word_sheets / sizeof word_sheets[0] && width == LETTERS_WIDE && height == LETTERS_WIDE; i++) {
    if (!hash) hash = fnv(source, bytes);
    if (word_sheets[i].bytes_hash == hash) found = 1, dress_words(i, address);
  }
  for (size_t i = 0; i < sizeof colossus_sheets / sizeof colossus_sheets[0] && width == LETTERS_WIDE && height == LETTERS_WIDE; i++) {
    if (!hash) hash = fnv(source, bytes);
    if (colossus_sheets[i].bytes_hash == hash) found = 1, dress_colossus(i, address);
  }
  if (found && job_count) dress_option_word(hash);
  if (!found) forget(address);
  return job_count ? enlarge(address, picture, wide, high) : 0;
}
