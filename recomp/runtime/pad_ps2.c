// Sonic Unleashed's PlayStation 2 controls on a modern controller (pad_ps2.h).
//
// The PS2 game uses Cross to accept and jump, Circle to go back, boost as Sonic and hit
// with the right hand as the Werehog. The Wii game on a Classic Controller accepts with a
// but jumps with b, boosts with x and hits right-handed with x too. So which Classic button
// a PS2 button stands for depends on where the game is. Its memory says, found by
// comparing memory between menus, play as Sonic and as the Werehog in three regions, the
// pause menu, hints and mission cards:
//
//   0x80761858  0 without a character (menus, the map, loading). It isn't enough to tell who
//               is played: the Werehog's missions put 2 here, but his acts put 1, like Sonic's
//   0x807618a4  the stage's characters, 12 bytes each: the character and, 4 further, 0 for Sonic
//               and 1 for the Werehog. 0x807618d0 is the number of the one being played: the
//               temples of Gaia have both, and the gates between them change it
//   0x80761844  frames played in this stage: it counts while the player has the controller
//               and stands still under the pause menu, a hint or a mission card
//   0x8076184c  frames since the stage was loaded: it stands still under the same, but counts
//               before the player has the controller and after the goal too
//   0x806bc574  "_cla", the ending of the Classic Controller's version of Chip's advice
//   0x8081fa04  1 while the pause menu (or a box over it) is up
//
// Buttons by where they sit (pad_map.h): Cross is the bottom one (PAD_B), Circle the right
// (PAD_A), Square the left (PAD_Y) and Triangle the top (PAD_X). The Classic Controller's
// x and y are the remote's 1 and 2 in input.h.
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "guest_memory.h"
#include "input.h"
#include "modern_kick.h"
#include "modern_rings.h"
#include "pad_icons.h"
#include "pad_ps2.h"
#include "video_menu.h"
#include "button_words.h"
#include "werehog_360.h"
#include "werehog_moves.h"

static uint32_t guest_word(uint32_t address) {
  const uint8_t *at = GUEST_BASE + (address & 0x01ffffffu);
  return (uint32_t)at[0] << 24 | (uint32_t)at[1] << 16 | (uint32_t)at[2] << 8 | at[3];
}

int pad_ps2_wanted(void) {
  static int wanted = -1;
  if (wanted < 0) {
    const char *off = getenv("WII_RECOMP_PS2_CONTROLS");
    if (off && !strcmp(off, "0")) wanted = 0;
  }
  return wanted != 0 && pad_ps2_game();
}

// The disc's ID is the first thing in memory once the game is loaded.
int pad_ps2_game(void) {  // Asked for every draw, so in two looks instead of a call.
  uint32_t first;
  uint16_t last;
  memcpy(&first, GUEST_BASE, 4), memcpy(&last, GUEST_BASE + 4, 2);
  return first == __builtin_bswap32(0x52535645u) && last == __builtin_bswap16(0x3850u);  // RSVE8P
}

// With a Classic Controller plugged in, the game is set to it, whatever it had: a new one is set to the remote and Nunchuk.
uint32_t pad_ps2_controller(uint32_t set) { return input_attachment(0) == ATTACHMENT_CLASSIC ? 1 : set; }
uint32_t pad_ps2_rumbles_as(uint32_t controller) { return controller == 1 && pad_ps2_game() ? 0 : controller; }
uint32_t pad_ps2_rumbles_plugged(uint32_t plugged) { return (plugged & 4) && pad_ps2_game() ? plugged | 2 : plugged; }

// The switch is the modern boost's own, which the options menu changes.
int pad_ps2_modern(void) { return video_settings_modern() && pad_ps2_wanted(); }
// The keyboard's keys are bound to what they do in play, and stay so.
int pad_ps2_quick_ps2(void) { return video_settings_quick_ps2() && pad_ps2_wanted() && pad_icons_style_now() != PAD_ICONS_KEYBOARD; }
int pad_ps2_werehog_modern(void) { return video_settings_werehog() != WEREHOG_ORIGINAL && pad_ps2_wanted(); }

int modern_controls_on(void) { return pad_ps2_modern() && input_attachment(0) == ATTACHMENT_CLASSIC; }
static atomic_int trigger_crouch;  // The crouch's button comes from L2 or R2 alone.
int modern_controls_drift_only(void) { return atomic_load(&trigger_crouch) && modern_controls_on(); }
int modern_controls_stomp_allowed(void) { return !modern_controls_on() || !atomic_load(&trigger_crouch); }
int modern_controls_rings_held(void) { return (input_buttons(0) & BUTTON_A) != 0; }

enum { MODE_MENU, MODE_SONIC, MODE_WEREHOG };

static double seconds_now(void) {
  struct timespec now;
  clock_gettime(CLOCK_MONOTONIC, &now);
  return (double)now.tv_sec + now.tv_nsec / 1e9;
}

// Asked once a frame while the game waits for the dash at the start of a stage: whether its
// button is the boost's.
static _Atomic double dash_asked = -1;
int modern_controls_dash(void) {
  atomic_store(&dash_asked, seconds_now());
  return (input_buttons(0) & BUTTON_ONE) != 0;
}

// The low kick (experiment_modern_moves.py): the crouch's button pressed twice in a short while,
// and how long the kick has been going on. The game asks once a frame, with the frame's length.
static const float KICK_TAPS_SECONDS = 0.3f, KICK_TURN_SECONDS = 0.5f;
static uint32_t kick_sonic;  // Who is kicking, or 0.
static float kick_seconds;
int modern_moves_crouch_held(void) { return (input_buttons(0) & BUTTON_TWO) != 0; }

// 1 when a kick is asked for, -1 when one has just ended, else 0. on_ground is -1 to start it.
int modern_moves_kick(uint32_t sonic, int on_ground, float seconds) {
  static int held;
  static float since = 1;
  if (on_ground < 0) {
    kick_sonic = sonic;
    kick_seconds = 0;
    return 0;
  }
  // The count of frames since the stage was loaded jumps when a saved state is loaded: there he isn't kicking.
  static uint32_t frame;
  uint32_t last = frame;
  frame = guest_word(0x8076184cu);
  if (frame - last > 60) {
    kick_sonic = 0;
    modern_rings_forget();
  }
  int now = modern_moves_crouch_held() && !atomic_load(&trigger_crouch) && !pad_icons_quick_time(), asked = 0;
  since += seconds;
  if (now && !held) {
    asked = on_ground && since <= KICK_TAPS_SECONDS;
    since = asked ? 1 : 0;  // A third press begins another pair.
  }
  if (!on_ground) since = 1;
  held = now;
  if (kick_sonic) {
    kick_seconds += seconds;
    if (kick_seconds < modern_kick_length() && on_ground && kick_sonic == sonic) return 0;
    kick_sonic = 0;
    return -1;
  }
  return asked;
}

int modern_moves_kicking(uint32_t sonic) { return sonic && kick_sonic == sonic; }
float modern_moves_kick_seconds(void) { return kick_sonic ? kick_seconds : -1; }

// How far around he is, in radians, without the Xbox 360's kick, which turns him itself (modern_kick.c). He starts and stops gently, for he has yet to get down.
float modern_moves_turn(uint32_t sonic) {
  float part = modern_moves_kicking(sonic) && !modern_kick_ready() ? kick_seconds / KICK_TURN_SECONDS : 1;
  return part >= 1 ? 0 : 6.2831853f * part * part * (3 - 2 * part);
}

// The first page of a line of Chip's, or the second: how many letters it has, and the first.
// Names are padded with @, and what follows starts on a multiple of four.
static uint32_t *advice_page(uint8_t *file, size_t bytes, const char *line, const char *page, uint32_t *count) {
  size_t name = strlen(line), at = 0;
  while (at + name < bytes && memcmp(file + at, line, name)) at += 4;
  while (at + 12 < bytes && memcmp(file + at, page, 8)) at += 4;
  if (at + 12 >= bytes) return 0;
  uint32_t letters;
  memcpy(&letters, file + at + 8, 4);
  *count = __builtin_bswap32(letters);
  return *count < 1000 && at + 12 + *count * 4 <= bytes ? (uint32_t *)(file + at + 12) : 0;
}

static uint32_t last_letter(const uint32_t *page, uint32_t count) {
  uint32_t last = 0;
  for (uint32_t i = 0; i < count; i++) {
    uint32_t letter = __builtin_bswap32(page[i]);
    if (letter > last) last = letter;
  }
  return last;
}

// Chip says to press Cross to home in, with the sign he also uses for the jump, so the sign
// can't be painted over as the others are (pad_icons.c): with the modern boost those two
// lines get the boost's instead, as their file is read. The signs are the last letters of a
// stage's sheet, so the line about jumping gives Cross and the one about boosting, Circle.
void modern_controls_advice(uint32_t address) {
  werehog_advice(address);
  button_words_read(address);
  enum { LONGEST = 64 << 10 };  // The longest of the six languages is 52 KB.
  uint32_t place = address & 0x3fffffffu;
  if (!pad_ps2_modern() || (address & 3) || place < 0x10000000u || place + LONGEST > 0x14000000u) return;
  uint8_t *file = GUEST_BASE + place;
  uint32_t jump_count, boost_count, count;
  uint32_t *jump = advice_page(file, LONGEST, "ct_SG_05_CP_01_ps2", "no_00@@@", &jump_count);
  if (!jump) return;  // Another stage's, or not Chip's.
  uint32_t *boost = advice_page(file, LONGEST, "ct_SG_05_CP_09_ps2", "no_00@@@", &boost_count);
  if (!boost) return;
  uint32_t cross = last_letter(jump, jump_count), circle = last_letter(boost, boost_count);
  static const char *const lines[][2] = {{"ct_SG_05_CP_04_ps2", "no_01@@@"}, {"ct_SG_05_CP_05_ps2", "no_00@@@"}};
  int changed = 0;
  for (int i = 0; i < 2; i++) {
    uint32_t *page = advice_page(file, LONGEST, lines[i][0], lines[i][1], &count);
    for (uint32_t k = 0; page && k < count; k++) {
      if (__builtin_bswap32(page[k]) == cross) page[k] = __builtin_bswap32(circle), changed++;
    }
  }
  if (changed) fprintf(stderr, "controllers: Chip names the boost's button for the homing attack (%d lines)\n", changed);
}

// A stage's clock that hasn't moved for this long means a box is over the game, unless a
// quick-time button is showing: then the player's own buttons are asked for, clock or no clock.
static const double STILL_SECONDS = 0.15;

static atomic_int place_now;
static atomic_int countdown;  // Sonic stands at the start of a stage, his clock not yet started.

// Chip's advice names the controller's buttons, in a version for each. The game adds one of
// these endings to a line's name to find it; the Classic Controller's gives way to the
// PlayStation 2's, whose buttons are signs pad_icons.c can paint over. Looked at each time,
// since loading the game or a save state puts back what was there.
static void advise_as_ps2(void) {
  uint8_t *ending = GUEST_BASE + (0x806bc574u & 0x01ffffffu);
  if (pad_ps2_wanted() && !memcmp(ending, "_cla", 5)) memcpy(ending, "_ps2", 4);
}

// Who is played, 1 for Sonic and 2 for the Werehog, or 0 without a character. *both is set in a
// stage that has the two of them, a temple of Gaia.
static int character_now(int *both) {
  *both = guest_word(0x807618a4u) && guest_word(0x807618b0u);
  if (!guest_word(0x80761858u)) return 0;
  uint32_t which = guest_word(0x807618d0u);
  return which < 4 && guest_word(0x807618a8u + 12 * which) == 1 ? 2 : 1;
}

static int mode_now(void) {
  advise_as_ps2();
  static uint32_t last_frames;
  static double moved_at;
  int both, character = character_now(&both);
  uint32_t frames = guest_word(0x80761844u);
  // Coming into a temple through a gate, the game never starts the count of frames played.
  int uncounted = both && frames == 0;
  if (uncounted) frames = guest_word(0x8076184cu);
  double now = seconds_now();
  if (frames != last_frames) {
    last_frames = frames;
    moved_at = now;
  }
  int paused = guest_word(0x8081fa04u) != 0, still = now - moved_at > STILL_SECONDS && !pad_icons_quick_time();
  countdown = character == 1 && !paused && !uncounted && frames == 0;
  int mode = !character || paused || still ? MODE_MENU : character == 2 ? MODE_WEREHOG : MODE_SONIC;
  int place = !character || paused ? PAD_PS2_MENUS
              : still ? (character == 2 ? PAD_PS2_HINT_WEREHOG : PAD_PS2_HINT_SONIC)
              : character == 2 ? PAD_PS2_WEREHOG : PAD_PS2_SONIC;
  atomic_store(&place_now, place);
  return mode;
}

int pad_ps2_countdown(void) { return atomic_load(&countdown); }

int pad_ps2_place(void) { return atomic_load(&place_now); }

int pad_ps2_look(void) {
  mode_now();
  return atomic_load(&place_now);
}

typedef struct { uint32_t from, to; } Pair;

static const Pair shared[] = {
  {PAD_PLUS, BUTTON_PLUS}, {PAD_MINUS, BUTTON_MINUS}, {PAD_HOME, BUTTON_HOME},
  {PAD_UP, BUTTON_UP}, {PAD_DOWN, BUTTON_DOWN}, {PAD_LEFT, BUTTON_LEFT}, {PAD_RIGHT, BUTTON_RIGHT},
  {PAD_ZL, BUTTON_CLASSIC_ZL}, {PAD_ZR, BUTTON_CLASSIC_ZR},
};
// Menus: Cross accepts (a), Circle goes back (b).
static const Pair menu[] = {
  {PAD_B, BUTTON_A}, {PAD_A, BUTTON_B}, {PAD_Y, BUTTON_TWO}, {PAD_X, BUTTON_ONE},
  {PAD_L, BUTTON_CLASSIC_L}, {PAD_R, BUTTON_CLASSIC_R},
};
// With a Nintendo controller chosen, menus answer to the buttons it has A and B on: A, the
// right one, accepts and B, the bottom one, goes back.
static const Pair menu_nintendo[] = {
  {PAD_A, BUTTON_A}, {PAD_B, BUTTON_B}, {PAD_Y, BUTTON_TWO}, {PAD_X, BUTTON_ONE},
  {PAD_L, BUTTON_CLASSIC_L}, {PAD_R, BUTTON_CLASSIC_R},
};
// Sonic: Cross jumps and homes in (b), Circle boosts (x), Square crouches, slides,
// drifts and stomps (y), L1 and R1 quick-step (L, R).
static const Pair sonic[] = {
  {PAD_B, BUTTON_B}, {PAD_A, BUTTON_ONE}, {PAD_Y, BUTTON_TWO}, {PAD_X, BUTTON_A},
  {PAD_L, BUTTON_CLASSIC_L}, {PAD_R, BUTTON_CLASSIC_R},
};
// Sonic with the modern boost: Square boosts, and in the air homes in on a target (x), Circle
// crouches, slides, drifts and stomps (y), Triangle runs along rings (a, which the Wii's Sonic
// has no use for). What x and a do is changed in the game (experiment_modern_controls.py).
static const Pair sonic_modern[] = {
  {PAD_B, BUTTON_B}, {PAD_A, BUTTON_TWO}, {PAD_Y, BUTTON_ONE}, {PAD_X, BUTTON_A},
  {PAD_L, BUTTON_CLASSIC_L}, {PAD_R, BUTTON_CLASSIC_R},
};
// The Werehog: Cross jumps and throws (b), Circle hits right-handed (x), Square
// left-handed (y), and throws too (werehog_moves.c), Triangle with both (a), L1 blocks (L), R1
// grabs (R), as Circle does with his modern style when there is something to climb or open. R2 lets him loose, as L2 does, or with his modern style dashes.
static const Pair werehog[] = {
  {PAD_B, BUTTON_B}, {PAD_A, BUTTON_ONE}, {PAD_Y, BUTTON_TWO}, {PAD_X, BUTTON_A},
  {PAD_L, BUTTON_CLASSIC_L}, {PAD_R, BUTTON_CLASSIC_R},
};

static uint32_t mapped(uint32_t buttons, const Pair *pairs, size_t count) {
  uint32_t out = 0;
  for (size_t i = 0; i < count; i++) {
    if (buttons & pairs[i].from) out |= pairs[i].to;
  }
  return out;
}

static uint32_t usual_buttons(const PadInput *pad) {
  uint32_t buttons = pad->buttons;
  // Start and Select together would open the Wii's Home menu: SDL reports an Xbox
  // controller's middle button while both are held.
  if (buttons & (PAD_PLUS | PAD_MINUS)) buttons &= ~(uint32_t)PAD_HOME;
  int mode = mode_now();
  static int shown = -1;
  if (mode != shown) {
    static const char *names[] = {"menus", "Sonic", "the Werehog"};
    fprintf(stderr, "controllers: PS2 buttons, for %s\n", names[mode]);
    shown = mode;
  }
  if (mode != MODE_SONIC) atomic_store(&trigger_crouch, 0);
  const Pair *in_menus = pad_icons_chosen() == PAD_ICONS_SWITCH ? menu_nintendo : menu;
  uint32_t out = mapped(buttons, shared, sizeof shared / sizeof *shared);
  if (mode == MODE_WEREHOG && (buttons & PAD_ZR) && pad_ps2_werehog_modern()) out = (out & ~(uint32_t)BUTTON_CLASSIC_ZR) | BUTTON_WEREHOG_DASH;
  // Circle pressed with a pole, a door or the like in reach of the modern Werehog takes hold of it,
  // which is R's work, for as long as it is held, even if the clock stops meanwhile. At any other
  // time it hits.
  static int hold, held_before;
  int circle = (buttons & PAD_A) != 0;
  if (!circle) hold = 0;
  else if (!held_before && mode == MODE_WEREHOG && pad_ps2_werehog_modern() && werehog_target()) hold = 1;
  held_before = circle;
  if (hold) {
    buttons &= ~(uint32_t)PAD_A;
    out |= BUTTON_CLASSIC_R;
  }
  if (mode == MODE_WEREHOG && (buttons & PAD_L) && (buttons & PAD_R)) {
    // L1 and R1 together let the Werehog loose, the Wii's ZL: not a block and a grab.
    return out | BUTTON_CLASSIC_ZL | mapped(buttons & ~(PAD_L | PAD_R), werehog, sizeof werehog / sizeof *werehog);
  }
  // Circle pressed for the dash at the start of a stage goes on being the boost until it is let
  // go: he shouldn't crouch. The dash is asked for from the count to a moment after it.
  static int dash_circle;
  static uint32_t before;
  if (!(buttons & PAD_A)) dash_circle = 0;
  else if (!(before & PAD_A) && seconds_now() - atomic_load(&dash_asked) < 0.1) dash_circle = 1;
  before = buttons;
  if (mode == MODE_MENU && countdown) {
    // The start dash in the count before a stage is the boost's button (Classic x), but
    // the clock is still, so the menus' buttons are in: there Circle is the boost, and not the
    // menus' back (b), which would spoil the dash. With the modern boost Square is too, and
    // Triangle, the menus' x, isn't.
    static int told;
    uint32_t boost = pad_ps2_modern() ? PAD_Y | PAD_A : PAD_A, not_menu = pad_ps2_modern() ? boost | PAD_X : boost;
    if (!told && (buttons & boost)) fprintf(stderr, "controllers: %s starts the dash in the countdown\n", buttons & PAD_A ? "Circle" : "Square"), told = 1;
    dash_circle = pad_ps2_modern() && (buttons & PAD_A);
    // A card can be over the count, and a Nintendo controller's A is what answers it (a). The dash is x and a, so it doesn't mind.
    uint32_t accept = in_menus == menu_nintendo && (buttons & PAD_A) ? BUTTON_A : 0;
    return out | mapped(buttons & ~not_menu, in_menus, sizeof menu / sizeof *menu) | (buttons & boost ? BUTTON_ONE : 0) | accept;
  }
  if (mode == MODE_MENU) return out | mapped(buttons, in_menus, sizeof menu / sizeof *menu);
  if (mode == MODE_WEREHOG) return werehog_360_buttons(out | mapped(buttons, werehog, sizeof werehog / sizeof *werehog));
  if (pad_ps2_modern()) {
    if (dash_circle) buttons = (buttons & ~(uint32_t)PAD_A) | PAD_Y;
    // L2 and R2 drift, and do nothing else. They press the crouch's button, whose other work the
    // game leaves undone while modern_controls_drift_only or modern_controls_stomp_allowed says
    // so. A quick-time button must be the one asked for.
    int drifting = (buttons & (PAD_ZL | PAD_ZR)) && !pad_icons_quick_time();
    // Once let go they still count for a moment: the game sees the button for one frame more.
    static double let_go;
    if (drifting) let_go = seconds_now();
    atomic_store(&trigger_crouch, !(buttons & PAD_A) && (drifting || seconds_now() - let_go < 0.1));
    return out | mapped(buttons, sonic_modern, sizeof sonic_modern / sizeof *sonic_modern) | (drifting ? BUTTON_TWO : 0);
  }
  return out | mapped(buttons, sonic, sizeof sonic / sizeof *sonic);
}

// A quick-time event's buttons as the PlayStation 2 version has them (pad_ps2_quick_ps2).
static const Pair quick_ps2[] = {{PAD_A, BUTTON_A}, {PAD_B, BUTTON_B}, {PAD_X, BUTTON_ONE}, {PAD_Y, BUTTON_TWO}};

// What a button is for is settled as it is pressed: one pressed while the event's button shows
// answers it until it is let go, and one held from before is not an answer, nor in the way of one.
uint32_t pad_ps2_buttons(const PadInput *pad) {
  static const uint32_t faces = PAD_A | PAD_B | PAD_X | PAD_Y;
  static uint32_t before, answers;
  int on = pad_ps2_quick_ps2(), asked = on && pad_icons_quick_time();
  uint32_t pressed = pad->buttons & ~before & faces;
  answers = !on ? 0 : (asked ? answers | pressed : answers & ~pressed) & pad->buttons;
  before = pad->buttons;
  PadInput rest = *pad;
  rest.buttons &= ~(asked ? faces : answers);
  return usual_buttons(&rest) | mapped(answers, quick_ps2, sizeof quick_ps2 / sizeof *quick_ps2);
}
