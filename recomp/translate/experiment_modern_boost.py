"""EXPERIMENT, Sonic Unleashed (RSVE8P) only: a "modern" boost, as in the Xbox 360 version,
that can be switched on in place of the original one. Its speed is the original's.

How the Wii boost works (measured, see Documentation/RSVE8P_BOOST_MODERNO.md): the Chaos
Energy bar is a pool (sonic+3472, 20 a segment, value 308 of the game's tuning) and a segment
in use (sonic+3496, with its "in use" flag at sonic+3488). A press, when the pool holds a whole
segment (f_80112f24), moves one segment out of the pool (f_80111bb8). The boost then spends
that segment at 10 a second (value 176) whether the button is held or not, and ends when it is
empty: two seconds a press.

What the modern boost changes, all in the boost's own update (f_800cd614, its boosting part
at L_800cd704) and in the two functions above:
- it lasts while the button is held: when the segment in use is nearly spent and the pool
  still has energy, the next segment (or what is left) is moved in, so it doesn't stop;
- letting go of the button ends it, and what was left of the segment goes back to the pool;
- it starts with any energy in the pool, not only a whole segment;
- sliding or brushing a wall sideways doesn't end it, as on the Xbox 360: the Wii's update
  ends a boost when Sonic's state is one of Brake, Drift, Sliding or RubWall (names it
  compares, f_80088e74 giving 1 for the same), and with the modern boost Sliding and RubWall
  are let through, RubWall only while Sonic still runs about the way he faces (brushing the
  wall sideways). Running into a wall, or boosting in front of one, still ends it at once,
  as on the Wii;
- in the air it lasts a while (1.5 seconds, "segundos_en_el_aire" in the file below) and
  then stops by itself; Sonic's state flag 26 says he is in the air. After that, as after
  letting go, a new press is needed. The flag stays on while he grinds on a rail too, so the
  time doesn't count there (his state's name tells): on a rail it lasts while the button is held.
- it starts the way Sonic faces, not the way the camera looks, and the camera comes round after;
- it steers with the Xbox 360's force. The Wii's boost turns with a force of 10 (f_8009de2c),
  nearly nothing at its speed, and the Xbox 360's with 50;
- hitting an enemy with it doesn't slow the game to a twentieth for five frames;
- it runs through a box, or anything else that breaks. The Wii's boost breaks it too, but in the
  same frame, just before, the box counts as a wall and Sonic falls on his back.

What it spends and earns is the Xbox 360's (read from its code, see the same document). There
the bar holds 50 at the first level and 100 at the last; here, 60 and 120, so everything is
1.2 times the Xbox 360's: 4 a press, 5 in the air, 6 a second, 1.25 a ring and 0.02 more for
each unit of speed, 2 for each hit on an enemy, 7 a second drifting. The Wii pays drifts and
runs of enemies when their message leaves the screen, seconds later (f_8011fc18): with the modern
boost that payment is nothing, since it was made at once.

It has no levels. The Wii's bar starts empty and three segments long, and at 30, 60 and 90 rings
Sonic goes up a level (sonic+3484, from value 309 to 310 of the tuning): one more segment, a full
bar, a message, and a higher top speed on foot (37.8, 40.3, 42.8 and 45, f_801128bc); a hit takes
a level away, with a piece of the bar's frame breaking off. With the modern boost he is at the last
level all along and nothing breaks off; a stage starts with the bar empty, whether it is entered,
started again or tried again after dying. Going back to the original gives him the level his rings are worth.

The boost button is the game's pad bit 8, held being the pad's word +0 (f_80096d0c), which is
what the game itself tests (with word +8, "just pressed") to start a boost (f_80112c8c).

It is switched in boost-moderno.ini, where the game runs (BOOST_MODERNO_INI names another
file): "activado = 1" or "activado = 0", and "segundos_en_el_aire = 1.5". The options menu
changes the first (recomp/runtime/video_menu.c), at once; the second is read at the first boost.

emit.py calls add_hooks on every title it writes. Any other game has none of these
functions, and one whose functions don't look as expected (another version) is left alone.

By hand, on a build written before: python recomp/translate/experiment_modern_boost.py <build dir>/generated
"""
import sys
from pathlib import Path

MARK = "/* modern_boost */"
END = MARK + " /* end */"
INCLUDE = '#include "functions.h"\n'

# Shared code, put once, in the file with the boost's update; the others declare it.
CODE = MARK + r"""
#include <stdio.h>
#include <stdlib.h>
int video_settings_modern(void);  /* The options menu's switch. */
int super_sonic_is(uint32_t sonic);
static uint32_t modern_boost_frames;  /* Of boosting, counted. */
static float modern_boost_air_limit = 1.5f;  /* Seconds a boost lasts in the air. */
int modern_boost_on(void) {
  static int read;
  if (!read) {
    read = 1;
    const char *path = getenv("BOOST_MODERNO_INI");
    FILE *file = fopen(path && *path ? path : "boost-moderno.ini", "r");
    char line[256];
    float seconds;
    while (file && fgets(line, sizeof line, file)) {
      if (sscanf(line, " segundos_en_el_aire = %f", &seconds) == 1 && seconds > 0) modern_boost_air_limit = seconds;
    }
    if (file) fclose(file);
    fprintf(stderr, "modern boost: %s, %.2f seconds in the air\n", video_settings_modern() ? "on" : "off", modern_boost_air_limit);
  }
  return video_settings_modern();
}
static float modern_boost_float(uint32_t address) { uint32_t bits = rd32(address); float value; memcpy(&value, &bits, 4); return value; }
/* Moves energy into (more > 0) or out of the pool, through the game's own function, which
   keeps the pool between 0 and the bar's length. */
static void modern_boost_pool(uint32_t sonic, double more) { cpu.r[3] = sonic; cpu.f[1] = cpu.p[1] = more; f_80111784(); }
/* Called each frame the boost is on and not ending (sonic in r25, the boost in r23). Returns
   1 when it ended the boost. Only registers the code after it sets again are changed. */
static float modern_boost_air, modern_boost_last_keep;
/* How well Sonic's facing (the first row of his turn, sonic+208) lines up with where he moves
   (his velocity, sonic+368): brushing a wall sideways he still runs about the way he faces (above
   0.08 even hitting it at 40 degrees); facing a wall, or turning into it at 50 degrees or
   more, the game slides him along it square to his facing (0 or less). */
static float modern_boost_along(uint32_t sonic) {
  float dot = 0, speed = 0;
  for (int i = 0; i < 3; i++) {
    float v = modern_boost_float(sonic + 368 + 4 * i);
    dot += v * modern_boost_float(sonic + 208 + 4 * i), speed += v * v;
  }
  return speed > 1 ? dot / __builtin_sqrtf(speed) : 0;
}
/* Whether he is on a rail, by his state's name: "Grind", "GrindSquat", "GrindDamageMiddle" or
   "LandGrindJumpShort". Those of a jump off one begin with "GrindJump" or "GrindSideJump". */
static int modern_boost_on_rail(uint32_t sonic) {
  Cpu before = cpu;
  char name[24] = {0};
  cpu.r[3] = sonic; f_800976b8();
  if (cpu.r[3]) f_8000aed8();
  uint32_t text = cpu.r[3];
  for (int i = 0; text && i < 23 && (name[i] = (char)rd8(text + i)); i++) {}
  cpu = before;
  return !strncmp(name, "LandGrind", 9) || (!strncmp(name, "Grind", 5) && !strstr(name, "Jump"));
}
static int modern_boost_step(uint32_t boost, uint32_t sonic) {
  modern_boost_frames++;
  cpu.r[3] = sonic; cpu.r[4] = 8; f_80096d0c();
  int held = cpu.r[3] != 0;
  /* Super Sonic (experiment_super_sonic.py) spends his rings and not the bar. */
  if (super_sonic_is(sonic)) {
    if (held) wr32(sonic + 3496, 0x41a00000u);
  }
  float segment = modern_boost_float(sonic + 3496);
  /* A boost starts with its shortest time (boost+28) at its full value and counts it down:
     when it is higher than last frame, this is a new boost. */
  float keep = modern_boost_float(boost + 28);
  if (keep > modern_boost_last_keep + 0.01f) modern_boost_air = 0;
  modern_boost_last_keep = keep;
  /* In the air it lasts a while and stops by itself. Sonic's state flag 26 (f_800b2e14) is
     on while he is in the air, or on a rail, 16 while he is on the ground. */
  cpu.r[3] = sonic; cpu.r[4] = 26; f_800b2e14();
  if (!cpu.r[3] || modern_boost_on_rail(sonic)) modern_boost_air = 0;
  else { cpu.r[3] = sonic; f_800ab1a8(); modern_boost_air += (float)cpu.f[1]; }
  if (!held || modern_boost_air > modern_boost_air_limit) {
    modern_boost_air = 0;
    if (segment > 0) modern_boost_pool(sonic, segment);
    cpu.r[3] = sonic; f_80111cd8();
    wr8(boost + 17, 1);
    cpu.r[3] = boost; f_800cdf10();
    return 1;
  }
  if (segment < 1.0f) {
    float pool = modern_boost_float(sonic + 3472), take = pool < 20.0f ? pool : 20.0f;
    if (take > 0) {
      modern_boost_pool(sonic, -(double)take);
      wr32(sonic + 3496, double_to_single(segment + take));
    }
  }
  return 0;
}
/* The Xbox 360's amounts, for a bar 1.2 times as long. */
#define MODERN_BOOST_BAR 1.2f
/* More energy, at once. The registers are left as they were. */
void modern_boost_gain(uint32_t sonic, float amount) {
  Cpu before = cpu;
  modern_boost_pool(sonic, amount * MODERN_BOOST_BAR);
  cpu = before;
}
static float modern_boost_speed(uint32_t sonic) {
  float x = modern_boost_float(sonic + 368), y = modern_boost_float(sonic + 372), z = modern_boost_float(sonic + 376);
  return __builtin_sqrtf(x * x + y * y + z * z);
}
/* What some rings are worth: more the faster he runs. */
float modern_boost_rings(uint32_t sonic, int rings) { return rings * (1.25f + 0.02f * modern_boost_speed(sonic)) * MODERN_BOOST_BAR; }
static int modern_boost_flag(uint32_t sonic, int flag) {
  Cpu before = cpu;
  cpu.r[3] = sonic; cpu.r[4] = flag; f_800b2e14();
  int on = cpu.r[3] != 0;
  cpu = before;
  return on;
}
/* Sonic's state flags: 20, boosting; 91, drifting. */
void modern_boost_drift(uint32_t sonic, uint32_t seconds) {
  if (modern_boost_flag(sonic, 91)) modern_boost_gain(sonic, 7 * modern_boost_float(seconds));
}
int modern_boost_running(uint32_t sonic) { return modern_boost_on() && modern_boost_flag(sonic, 20); }
/* He goes through what breaks: he boosts, or he is Super Sonic, at any speed, but for the bosses. */
int super_sonic_is(uint32_t sonic); int super_sonic_fights(void);
int modern_boost_rams(uint32_t sonic) { return modern_boost_running(sonic) || (super_sonic_is(sonic) && !super_sonic_fights()); }
/* Whether a wall Sonic runs into (f_800b38d8) is let through,
   for he goes through what breaks and it isn't the stage itself, whose kind is 40. What breaks is gone by the next
   frame; what is still there on the third is a wall after all.
   What was touched is at +32 of the contact, which r5 points to in every call but the one that
   returns to 0x8009ab24: there r5 is only a direction, 48 bytes below the contact. */
int modern_boost_through(uint32_t sonic, uint32_t wall) {
  static uint32_t last, since, seen;
  uint32_t contact = cpu.lr == 0x8009ab24u ? wall + 48 : wall, thing = rd32(contact + 32);
  if (!thing || !modern_boost_rams(sonic)) return 0;
  Cpu before = cpu;
  cpu.r[3] = thing; cpu.ctr = rd32(rd32(thing) + 24); dispatch(cpu.ctr);
  uint32_t kind = cpu.r[3] & 0x3f;
  cpu = before;
  if (kind == 40) return 0;
  if (thing != last || modern_boost_frames - seen > 2) last = thing, since = modern_boost_frames;
  seen = modern_boost_frames;
  return modern_boost_frames - since < 2;
}
/* The force the boost turns with: the Xbox 360's 50 for a stick up to 30 degrees off the way he
   runs, to hold a line, growing to the 80 it has at its strongest, at 60 degrees. The stick's
   direction is at sonic+208, and a stage that asks for more than this keeps its own. */
float modern_boost_turn(uint32_t sonic, float usual) {
  float dot = 0, stick = 0, speed = modern_boost_speed(sonic);
  for (int i = 0; i < 3; i++) {
    float way = modern_boost_float(sonic + 208 + 4 * i);
    dot += way * modern_boost_float(sonic + 368 + 4 * i), stick += way * way;
  }
  float cosine = stick > 0 && speed > 0 ? dot / (__builtin_sqrtf(stick) * speed) : 1;
  float part = (0.8660f - cosine) / (0.8660f - 0.5f);
  float force = 50 + 30 * (part < 0 ? 0 : part > 1 ? 1 : part);
  return force > usual ? force : usual;
}
/* No levels: Sonic stays at the last one. The game sets sonic+3480 to 0 and never reads it, so
   it says here that the level isn't one he earned; saved states keep it. */
static int modern_boost_value(uint32_t sonic, int which) { cpu.r[3] = sonic; cpu.r[4] = which; f_801113fc(); return cpu.r[3]; }
static int modern_boost_longer = 3;  /* Segments between the first level and the last. */
static int modern_boost_only_short;  /* The HUD on screen has no frame but the shortest (modern_boost_look). */
int modern_boost_shorter;  /* The HUD has to take a shorter frame for the bar, which it never does by itself. */
void modern_boost_level(uint32_t sonic, int starts) {
  int earned = rd32(sonic + 3480) == 0;
  if (!modern_boost_on() && earned) return;
  Cpu before = cpu;
  int last = modern_boost_value(sonic, 310), first = modern_boost_value(sonic, 309);
  modern_boost_longer = last - first;
  if (modern_boost_on()) {
    if (starts) modern_boost_only_short = 0;  /* The stage's HUD, still to come, says so again. */
    int level = modern_boost_only_short ? first : last, was = rd32(sonic + 3484);
    wr32(sonic + 3480, 0x3f800000u);
    wr32(sonic + 3484, level);
    if (level < was) modern_boost_pool(sonic, 0);  /* No more than the shorter bar holds. */
    if (starts) modern_boost_pool(sonic, 0);  /* Every stage and every try starts with the bar empty. */
  } else {
    int level = modern_boost_value(sonic, 309);
    /* The rings each level asks for, from the game's own table. */
    for (uint32_t rings = 0x807123b8u; level < last && rd32(sonic + 3460) >= rd32(rings); rings += 4) level++;
    wr32(sonic + 3480, 0);
    wr32(sonic + 3484, level);
    modern_boost_shorter = 1;
    modern_boost_pool(sonic, 0);  /* No more than the shorter bar holds. */
  }
  cpu = before;
}
/* Looks whether the HUD (its panes at hud+3532) has the longest frame. The temples of Gaia have a
   HUD of their own with only "idle_lv0", as the game takes Sonic back to the first level there:
   asked for a longer one it shows none. There the modern boost has the first level's bar too. */
void modern_boost_look(uint32_t hud) {
  if (!modern_boost_on() || !rd32(hud + 3532) || !rd32(rd32(hud + 3532))) return;
  Cpu before = cpu;
  cpu.r[1] -= 64; wr32(cpu.r[1], before.r[1]);
  uint32_t pane = cpu.r[1] + 16, name = cpu.r[1] + 24;
  const char *longest = "idle_lv0";
  for (uint32_t i = 0; i < 9; i++) wr8(name + i, (uint8_t)longest[i]);
  wr8(name + 7, (uint8_t)('0' + modern_boost_longer));
  cpu.r[3] = pane; cpu.r[4] = rd32(rd32(hud + 3532)); cpu.r[5] = 0x806b35c7u; f_801d9d1c();  /* "cp_boost_base" */
  cpu.r[3] = pane; f_8000a378();
  if (cpu.r[3]) {
    cpu.r[3] = pane; f_8000a358();
    cpu.r[4] = name; f_801decac();
    modern_boost_only_short = (int32_t)cpu.r[3] < 0;
  }
  cpu.r[3] = pane; cpu.r[4] = (uint32_t)-1; f_8015c9b8();
  cpu = before;
}
/* The frame of the bar at its longest (f_802fd42c, by the segments Sonic has at hud+4180 over the
   fewest at +4184, which the HUD hasn't asked for yet when a stage starts). */
void modern_boost_frame(uint32_t hud) {
  if (!modern_boost_on()) return;
  modern_boost_look(hud);
  Cpu before = cpu;
  uint32_t now = rd32(hud + 4180), fewest = rd32(hud + 4184);
  wr32(hud + 4180, modern_boost_only_short ? 0 : modern_boost_longer), wr32(hud + 4184, 0);
  cpu.r[3] = hud; f_802fd42c();
  wr32(hud + 4180, now), wr32(hud + 4184, fewest);
  cpu = before;
}
/* f_80111bb8 takes a whole segment out of the pool even when the modern boost started it
   with less: the segment gets what the pool really had, less what a press costs at once. */
float modern_boost_cost(uint32_t sonic) { return (modern_boost_flag(sonic, 26) ? 5 : 4) * MODERN_BOOST_BAR; }
static float modern_boost_had;
static uint32_t modern_boost_sonic;  /* Sonic, kept from the start: r31 is restored before the end. */
/* Whether Sonic's state, checked by the boost's update this frame, is "Sliding" or "RubWall". */
static uint32_t modern_boost_sliding;
""" + END + "\n"
DECLARATIONS = f"{MARK} int modern_boost_on(void); void modern_boost_gain(uint32_t, float); float modern_boost_rings(uint32_t, int); void modern_boost_drift(uint32_t, uint32_t); int modern_boost_running(uint32_t); int modern_boost_rams(uint32_t); int modern_boost_through(uint32_t, uint32_t); float modern_boost_turn(uint32_t, float); float modern_boost_cost(uint32_t); void modern_boost_level(uint32_t, int); extern int modern_boost_shorter; void modern_boost_frame(uint32_t); void modern_boost_look(uint32_t); void boost_bar_level(float level); int boost_sound_play(void); void boost_wave_start(void); int boss_opening_on(void);\n"
NEW_HOME = "void f_800cd614(void) {"

BOOSTING = "L_800cd704:;"
# (function, text the hook goes next to, the hook, whether it goes before the text).
HOOKS = [
    # The boost's update, at its boosting part.
    ("void f_800cd614(void) {", BOOSTING,
     f"{MARK} if (modern_boost_on() && modern_boost_step(cpu.r[23], cpu.r[25])) {{ cpu.r[3] = 0; goto L_800cd910; }}", False),
    # "Can a boost start?" on the ground and in the air: any energy will do.
    ("void f_80112f24(void) {", "cpu.f[31] = cpu.f[1];", f"{MARK} if (modern_boost_on()) cpu.f[31] = cpu.p[31] = 0.01;", False),
    ("void f_80112f94(void) {", "cpu.f[31] = cpu.f[1];", f"{MARK} if (modern_boost_on()) cpu.f[31] = cpu.p[31] = 0.01;", False),
    # The start of a boost's spending. The segment gets what the pool really had, up to a whole
    # one, less what a press costs at once: as on the Xbox 360, the bar drops by some at the
    # press and then drains.
    ("void f_80111bb8(void) {", "cpu.r[31] = cpu.r[3] | cpu.r[3];",
     f"{MARK} modern_boost_sonic = cpu.r[3]; modern_boost_had = modern_boost_float(cpu.r[3] + 3472);", False),
    ("void f_80111bb8(void) {", " if (1) { return; }",
     f"{MARK} if (modern_boost_on()) {{ float take = modern_boost_had < 20.0f ? modern_boost_had : 20.0f; "
     "float cost = modern_boost_cost(modern_boost_sonic); wr32(modern_boost_sonic + 3496, double_to_single(take - (take < cost ? take : cost))); }", True),
    # A wall run into, in r5 (Sonic in r3): the answer 0 is that it stops nobody.
    ("void f_800b38d8(void) {", "void f_800b38d8(void) {", f"{MARK} if (modern_boost_through(cpu.r[3], cpu.r[5])) {{ cpu.r[3] = 0; return; }}", False),
    # What the boost spends in this frame: 7.2 a second, not 10.
    ("void f_80111c18(void) {", "cpu.f[31] = cpu.f[1];", f"{MARK} if (modern_boost_on()) cpu.f[31] *= 0.72;", False),
    # Rings (Sonic in r30, how many in r31).
    ("void f_801115d8(void) {", "if (1) { cpu.lr = 0x80111624u; f_80111784(); }",
     f"{MARK} if (modern_boost_on()) cpu.f[1] = cpu.p[1] = modern_boost_rings(cpu.r[30], (int32_t)cpu.r[31]);", True),
    # Drifting, looked at each frame (Sonic in r30; r31, where the frame's length is).
    ("void f_8011f254(void) {", "cpu.r[31] = cpu.r[4] | cpu.r[4];",
     f"{MARK} if (modern_boost_on()) modern_boost_drift(cpu.r[30], cpu.r[31]);", False),
    # A hit on an enemy: every one is counted here, as kind 2 (r30), for the runs of them.
    ("void f_8011f8a4(void) {", "cpu.r[31] = cpu.r[5] | cpu.r[5];",
     f"{MARK} if (modern_boost_on() && cpu.r[30] == 2) modern_boost_gain(cpu.r[29], 2);", False),
    # The late payment for a drift or a run of enemies.
    ("void f_8011fc18(void) {", "if (1) { cpu.lr = 0x8011fc48u; f_80111784(); }",
     f"{MARK} if (modern_boost_on()) cpu.f[1] = cpu.p[1] = 0;", True),
    # Which way a boost starts (into r30, Sonic in r31): the way he faces (f_800974ac). The game
    # takes the stick's, and with no stick the camera's, unless f_8011b73c says not to; that
    # answer also has the boost's start turn him to the camera.
    ("void f_8011b7c0(void) {", "if (1) { cpu.lr = 0x8011b7f8u; f_8002e544(); }",
     f"{MARK} if (modern_boost_on()) {{ cpu.r[3] = cpu.r[30]; cpu.r[4] = cpu.r[31]; f_800974ac(); goto L_8011b8ec; }}", False),
    ("void f_8011b73c(void) {", "L_8011b7ac:;", f"{MARK} if (modern_boost_on()) cpu.r[3] = 0;", False),
    # The force the boost turns with (Sonic in r31).
    ("void f_8009de2c(void) {", "cpu.f[31] = cpu.p[31] = single_to_double(rd32((cpu.r[13] + -30652)));",
     f"{MARK} if (modern_boost_on()) cpu.f[31] = cpu.p[31] = modern_boost_turn(cpu.r[31], (float)cpu.f[31]);", False),
    # Sonic's hit on something (he is in r31) slows the whole game, to f1 of its speed for f2
    # seconds. Not when he boosts through it.
    ("void f_800fe354(void) {", "if (1) { cpu.lr = 0x800fe3f8u; f_800b847c(); }",
     f"{MARK} if (modern_boost_rams(cpu.r[31])) cpu.f[1] = cpu.p[1] = 1;", True),
    # The start of a stage, or of a new try (Sonic in r31): the last level, and the bar.
    ("void f_80111584(void) {", "if (1) { cpu.lr = 0x801115c4u; f_8011fcbc(); }", f"{MARK} modern_boost_level(cpu.r[31], 1);", True),
    # How fast he runs at his level, on foot and on a path: the first level's while a boss's opening
    # lasts (experiment_boss_steps.py), or he runs past the boss that is flying in.
    ("void f_801128bc(void) {", "if (1) { cpu.lr = 0x80112940u; f_80111b2c(); }", f"{MARK} if (modern_boost_on() && boss_opening_on()) cpu.r[3] = 0;", False),
    ("void f_80112588(void) {", "if (1) { cpu.lr = 0x80112740u; f_80111b2c(); }", f"{MARK} if (modern_boost_on() && boss_opening_on()) cpu.r[3] = 0;", False),
    # The same level when the mode is changed, or a saved state loaded, halfway (Sonic in r31).
    ("void f_800fb320(void) {", "if (1) { cpu.lr = 0x800fb388u; f_80111d00(); }", f"{MARK} modern_boost_level(cpu.r[31], 0);", True),
    # The HUD, when Sonic comes back after a fall, takes the shortest frame for the bar (its
    # animation "idle_lv0"): it takes the one for his level, as when that changes (the HUD in r31).
    ("void f_802ed85c(void) {", "cpu.r[30] = (uint32_t)(0);", f"{MARK} modern_boost_frame(cpu.r[31]);", True),
    # The HUD opening, as a stage starts: its animation "open" has the shortest frame too, and the
    # HUD doesn't look at the level until the countdown is over (the HUD in r31, or at r31+80).
    ("void f_802f4a08(void) {", "if (1) { cpu.lr = 0x802f4c98u; f_8015c9b8(); }", f"{MARK} modern_boost_frame(cpu.r[31]);", False),
    ("void f_802f4474(void) {", "if (1) { cpu.lr = 0x802f454cu; f_8015c9b8(); }", f"{MARK} modern_boost_frame(rd32(cpu.r[31] + 80));", False),
    # The HUD's own look at the bar, each frame, after it asked for the level (it is at r31+80).
    ("void f_802fdc38(void) {", "L_802fdd38:;", f"{MARK} modern_boost_look(rd32(cpu.r[31] + 80)); if (modern_boost_shorter) {{ modern_boost_shorter = 0; cpu.r[3] = rd32(cpu.r[31] + 80); f_802fd42c(); }}", False),
    # A hit takes no level away.
    ("void f_80111d6c(void) {", "if (1) { cpu.lr = 0x80111d8cu; f_80111a74(); }", f"{MARK} if (!modern_boost_on())", True),
    # The HUD's answer to it, "damage_lv0" and on: a piece of the bar's frame breaks off.
    ("void f_802ec1b8(void) {", "if (1) { cpu.lr = 0x802ec2acu; f_802fd584(); }", f"{MARK} if (!modern_boost_on())", True),
    # The HUD's look at the energy, each frame (Sonic in r31): the console paints the gauge as
    # one bar as full as the pool and the segment being spent, of the most the pool holds
    # (recomp/runtime/boost_bar.c).
    ("void f_800fb320(void) {", "if (1) { cpu.lr = 0x800fb388u; f_80111d00(); }",
     f"{MARK} if (modern_boost_on()) {{ cpu.r[3] = cpu.r[31]; f_80111838(); float most = (float)cpu.f[1]; "
     "float now = modern_boost_float(cpu.r[31] + 3472) + modern_boost_float(cpu.r[31] + 3496); boost_bar_level(most > 0 ? now / most : 0); }", False),
    # The HUD's other look at the pool (Sonic in r3), whose answer sets the length of the line
    # the console paints as the bar, in whole cells: with the modern boost, the most the pool
    # holds, so the bar can be drawn all the way along.
    ("void f_800fb2b4(void) {", "if (1) { cpu.lr = 0x800fb2d0u; f_801117f0(); }",
     f"{MARK} if (modern_boost_on()) f_80111838();", False),
    # The boost's update compares Sonic's state with "Sliding" (the name at r13-28656, the
    # call returns 1 when they are the same) among the states that end a boost; with the
    # modern boost a slide keeps it going.
    ("void f_800cd614(void) {", "if (1) { cpu.lr = 0x800cd830u; f_80088e74(); }",
     f"{MARK} modern_boost_sliding = cpu.r[3];", False),
    # The same for "RubWall" (the name at r13-28660), but only while Sonic brushes the wall
    # sideways: he still runs about the way he faces. Running into it, or boosting in front
    # of it, ends the boost as before. (r25 holds Sonic here.)
    ("void f_800cd614(void) {", "if (1) { cpu.lr = 0x800cd860u; f_80088e74(); }",
     f"{MARK} if (cpu.r[3] && modern_boost_along(cpu.r[25]) > 0.05f) modern_boost_sliding = 1;", False),
    ("void f_800cd614(void) {", "cpu.cr[0] = cr_compare((int32_t)cpu.r[28], 0);",
     f"{MARK} if (modern_boost_on() && modern_boost_sliding) cpu.r[28] = 0; modern_boost_sliding = 0;", True),
    # The game's start of a sound (the sound in r3). Sonic's boost starting, 0xa9050700, with the
    # modern boost on: the console plays the Xbox 360's boost instead, when the player has given
    # it (recomp/runtime/boost_sound.c), and the game is asked for no sound, which it ignores.
    # The shock wave bursts out from Sonic at the same moment (gx_vulkan_post.c).
    ("void f_802265a0(void) {", "cpu.r[26] = cpu.r[3] | cpu.r[3];",
     f"{MARK} if (modern_boost_on() && cpu.r[3] == 0xa9050700u) {{ boost_wave_start(); if (boost_sound_play()) cpu.r[3] = 0; }}", True),
]
NEEDED = ["f_80111784", "f_80111cd8", "f_80096d0c", "f_800cdf10", "f_800b2e14", "f_800ab1a8", "f_80111838", "f_800974ac", "f_801113fc", "f_802fd42c",
          "f_801d9d1c", "f_800976b8", "f_8000aed8", "f_8000a378", "f_8000a358", "f_801decac", "f_8015c9b8"]


def without_hooks(text):
    """The generated code as it was before this script changed it."""
    out, inside = [], False
    for line in text.splitlines(keepends=True):
        bare = line.strip()  # A hook put before a call has the space that was before the call.
        if bare == MARK:
            inside = True
        elif bare == END:
            inside = False
        elif not inside and not bare.startswith(MARK):
            out.append(line)
    return "".join(out)


def add_hooks(folder):
    """Adds the hooks to a folder of generated code. Returns what it did, or None when the
    functions aren't there (another game) or don't look as expected."""
    before = {path: path.read_text() for path in sorted(Path(folder).glob("*.c"))}
    declared = Path(folder, "functions.h")
    declared = declared.read_text() if declared.exists() else ""
    if any(f"void {name}(void);" not in declared for name in NEEDED):
        return None
    texts = {}
    for function, place, hook, first in HOOKS:
        found = [path for path, text in before.items() if function in text]
        if len(found) != 1:
            return None
        text = texts.get(found[0]) or without_hooks(before[found[0]])
        start = text.index(function)
        end = text.index("\n}\n", start)
        body = text[start:end]
        if body.count(place) != 1:
            return None
        body = body.replace(place, f"{hook}\n{place}" if first else f"{place}\n{hook}")
        texts[found[0]] = text[:start] + body + text[end:]
    for path, text in texts.items():
        if INCLUDE not in text:
            return None
        if NEW_HOME in text:
            # Needs the declarations of functions.h and memcpy, and everything below.
            text = text.replace(INCLUDE, INCLUDE + MARK + "\n#include <string.h>\n" + END + "\n" + CODE, 1)
        else:
            text = text.replace(INCLUDE, INCLUDE + DECLARATIONS, 1)
        if "modern_boost_float(" in text and NEW_HOME not in text:
            # Hooks elsewhere use the shared code's helpers: give that file its own copy of
            # the small ones it needs.
            text = text.replace(DECLARATIONS, DECLARATIONS + MARK + "\n"
                                "static float modern_boost_float(uint32_t address) { uint32_t bits = rd32(address); float value; memcpy(&value, &bits, 4); return value; }\n"
                                + ("static float modern_boost_had;\nstatic uint32_t modern_boost_sonic;\n" if "modern_boost_had" in text else "") + END + "\n", 1)
            if "#include <string.h>" not in text:
                text = text.replace(INCLUDE, INCLUDE + MARK + "\n#include <string.h>\n" + END + "\n", 1)
        if text != before[path]:  # Files left as they were aren't built again.
            path.write_text(text)
    for path, text in before.items():
        if path not in texts and MARK in text:  # Hooks an earlier version of this script put there.
            path.write_text(without_hooks(text))
    return ", ".join(sorted(path.name for path in texts)) + ": the modern boost can be switched on in boost-moderno.ini"


def main():
    done = add_hooks(sys.argv[1])
    print(done or "modern boost: the functions aren't there or don't look as expected; nothing changed")


if __name__ == "__main__":
    main()
